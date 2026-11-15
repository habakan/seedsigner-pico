// The webassembly port as the Pico runs SeedSigner: threads (as fibers, mpthreadport.c), double floats,
// and Python frames on the C stack, since modthread gives a thread only 128 words of pystack
#define MICROPY_CONFIG_ROM_LEVEL (MICROPY_CONFIG_ROM_LEVEL_EXTRA_FEATURES)
#define MICROPY_PY_THREAD (1)
#define MICROPY_PY_THREAD_GIL (0)
#define MICROPY_ENABLE_PYSTACK (0)
#define CSTACK_SIZE (240 * 1024)
#include <alloca.h> // frames off the pystack are alloca'd
// Every few bytecodes the VM offers the other fibers a turn, where a GIL port would release its GIL:
// SeedSigner's loading spinner never sleeps
#define MICROPY_VM_HOOK_COUNT (64)
#define MICROPY_VM_HOOK_INIT static unsigned int vm_hook_divisor = MICROPY_VM_HOOK_COUNT;
#define MICROPY_VM_HOOK_POLL if (--vm_hook_divisor == 0) { \
        vm_hook_divisor = MICROPY_VM_HOOK_COUNT; \
        extern void mp_web_vm_hook(void); \
        mp_web_vm_hook(); \
}
#define MICROPY_VM_HOOK_LOOP MICROPY_VM_HOOK_POLL
#define MICROPY_VM_HOOK_RETURN MICROPY_VM_HOOK_POLL
