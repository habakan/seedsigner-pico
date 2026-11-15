/* micropython-pil's display on a page: each band goes, as RGBA, into the canvas the page set as Module.screen */
#include <emscripten.h>
#include "display.h"

EM_JS(void, web_window, (int x0, int y0, int x1, int y1), {
    Module.screen.window(x0, y0, x1, y1);
});

EM_JS(void, web_write, (const uint8_t *data, size_t n), {
    Module.screen.write(HEAPU8.subarray(data, data + n));
});

void gfx_display_init(void) {
}

void gfx_display_window(int x0, int y0, int x1, int y1) {
    web_window(x0, y0, x1, y1);
}

void gfx_display_write(const uint8_t *data, size_t n) {
    web_write(data, n);
}
