// Threads as emscripten fibers: one runs at a time and they swap only where one waits (mpthreadport.c)
typedef struct {
    int locked;
} mp_thread_mutex_t;
typedef struct {
    int owner, count;
} mp_thread_recursive_mutex_t;

void mp_thread_gc_others(void);
void mp_web_wait_until(unsigned int until_ms);
