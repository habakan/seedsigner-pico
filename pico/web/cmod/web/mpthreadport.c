/* _thread on emscripten fibers. One fiber runs at a time and they swap only where one waits (a sleep or a
 * held lock), as SeedSigner's threads all do; the main fiber alone sleeps in the browser, so the page can paint */
#include <emscripten.h>
#include <emscripten/fiber.h>
#include <stdlib.h>
#include "py/runtime.h"
#include "py/gc.h"
#include "py/mphal.h"
#include "py/mperrno.h"

#define N_FIBERS 5 /* the main one and four threads */
#define C_STACK (128 * 1024)
#define ASYNC_STACK (32 * 1024)

typedef struct {
    emscripten_fiber_t fiber;
    mp_state_thread_t *state;
    void *(*entry)(void *);
    void *arg; /* modthread's args, on the GC heap: scanned until the thread takes them */
    uint32_t wake;
    int used;
    char *c_stack, *a_stack;
} web_fiber_t;

static web_fiber_t fibers[N_FIBERS];
static int cur, up;

mp_state_thread_t *mp_thread_get_state(void) {
    return fibers[cur].state ? fibers[cur].state : &mp_state_ctx.thread;
}

void mp_thread_set_state(mp_state_thread_t *state) {
    fibers[cur].state = state;
}

mp_uint_t mp_thread_get_id(void) {
    return cur + 1;
}

static bool due(int i, uint32_t now) {
    return fibers[i].used && (int32_t)(now - fibers[i].wake) >= 0;
}

static void swap_to(int next) {
    int prev = cur;
    cur = next;
    emscripten_fiber_swap(&fibers[prev].fiber, &fibers[next].fiber);
}

void mp_web_wait_until(uint32_t until) {
    if (!up) {
        int32_t d = (int32_t)(until - mp_hal_ticks_ms());
        emscripten_sleep(d > 0 ? d : 0);
        return;
    }
    fibers[cur].wake = until;
    for (;;) {
        uint32_t now = mp_hal_ticks_ms();
        int next = -1;
        for (int k = 1; k < N_FIBERS && next < 0; k++) {
            if (due((cur + k) % N_FIBERS, now)) next = (cur + k) % N_FIBERS;
        }
        if (next >= 0) {
            swap_to(next);
        } else if (due(cur, now)) {
            return;
        } else if (cur == 0) {
            uint32_t soonest = now + 16;
            for (int i = 1; i < N_FIBERS; i++) {
                if (fibers[i].used && (int32_t)(fibers[i].wake - soonest) < 0) soonest = fibers[i].wake;
            }
            if ((int32_t)(fibers[0].wake - soonest) < 0) soonest = fibers[0].wake;
            emscripten_sleep((int32_t)(soonest - now) > 0 ? soonest - now : 0);
        } else {
            swap_to(0); /* the main fiber sleeps for everyone */
        }
        if (due(cur, mp_hal_ticks_ms())) return;
    }
}

/* From the VM: after 10 ms running, the other fibers get a turn, and every 50 ms the main one lets the page paint */
void mp_web_vm_hook(void) {
    static uint32_t slice, painted;
    uint32_t now = mp_hal_ticks_ms();
    if (up && (int32_t)(now - slice) >= 10) {
        slice = now;
        mp_web_wait_until(now);
    } else if (!up && cur == 0 && (int32_t)(now - painted) >= 50) {
        painted = now;
        emscripten_sleep(0);
    }
}

void mp_hal_delay_ms(mp_uint_t ms) {
    mp_web_wait_until(mp_hal_ticks_ms() + ms);
}

static void fiber_main(void *p) {
    web_fiber_t *f = p;
    void *arg = f->arg;
    f->arg = NULL;
    f->entry(arg);
    f->used = 0, f->state = NULL;
    swap_to(0); /* never resumed: the slot's next thread starts its fiber afresh */
}

mp_uint_t mp_thread_create(void *(*entry)(void *), void *arg, size_t *stack_size) {
    if (!up) {
        static char main_astack[ASYNC_STACK];
        fibers[0].used = 1, fibers[0].a_stack = main_astack;
        emscripten_fiber_init_from_current_context(&fibers[0].fiber, main_astack, ASYNC_STACK);
        up = 1;
    }
    int i = 1;
    while (i < N_FIBERS && fibers[i].used) i++;
    if (i == N_FIBERS) mp_raise_OSError(MP_EAGAIN);
    web_fiber_t *f = &fibers[i];
    if (!f->c_stack && !(f->c_stack = malloc(C_STACK))) mp_raise_OSError(MP_ENOMEM);
    if (!f->a_stack && !(f->a_stack = malloc(ASYNC_STACK))) mp_raise_OSError(MP_ENOMEM);
    f->entry = entry, f->arg = arg, f->wake = mp_hal_ticks_ms(), f->used = 1;
    emscripten_fiber_init(&f->fiber, fiber_main, f, f->c_stack, C_STACK, f->a_stack, ASYNC_STACK);
    *stack_size = C_STACK - 8 * 1024; /* below the fiber's own frames */
    return i + 1;
}

void mp_thread_start(void) {
}

void mp_thread_finish(void) {
}

/* A suspended fiber keeps its pointers in its C stack and, unwound, its wasm locals in its asyncify buffer */
void mp_thread_gc_others(void) {
    for (int i = 0; i < N_FIBERS; i++) {
        web_fiber_t *f = &fibers[i];
        if (!f->used) continue;
        if (f->arg) gc_collect_root(&f->arg, 1);
        if (i == cur || !f->fiber.stack_ptr) continue;
        char *sp = f->fiber.stack_ptr, *base = f->fiber.stack_base;
        gc_collect_root((void **)sp, (base - sp) / sizeof(void *));
        char *ap = f->fiber.asyncify_data.stack_ptr;
        gc_collect_root((void **)f->a_stack, (ap - f->a_stack) / sizeof(void *));
    }
}

void mp_thread_mutex_init(mp_thread_mutex_t *m) {
    m->locked = 0;
}

int mp_thread_mutex_lock(mp_thread_mutex_t *m, int wait) {
    while (m->locked) {
        if (!wait) return 0;
        mp_web_wait_until(mp_hal_ticks_ms() + 1);
    }
    m->locked = 1;
    return 1;
}

void mp_thread_mutex_unlock(mp_thread_mutex_t *m) {
    m->locked = 0;
}

void mp_thread_recursive_mutex_init(mp_thread_recursive_mutex_t *m) {
    m->owner = m->count = 0;
}

int mp_thread_recursive_mutex_lock(mp_thread_recursive_mutex_t *m, int wait) {
    int me = cur + 1;
    while (m->owner && m->owner != me) {
        if (!wait) return 0;
        mp_web_wait_until(mp_hal_ticks_ms() + 1);
    }
    m->owner = me, m->count++;
    return 1;
}

void mp_thread_recursive_mutex_unlock(mp_thread_recursive_mutex_t *m) {
    if (--m->count == 0) m->owner = 0;
}
