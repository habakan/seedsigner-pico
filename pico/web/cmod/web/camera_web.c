/* The page's webcam as the camera: the page writes each frame's greys here (web_camera_frame), which
 * micropython-pil's camera op draws and _webcam.frame() hands to SeedSigner's image entropy */
#include <emscripten.h>
#include "py/obj.h"
#include "py/objarray.h"

static uint8_t frame[320 * 240];

const uint8_t *camera_frame(void) {
    return frame;
}

EMSCRIPTEN_KEEPALIVE uint8_t *web_camera_frame(void) {
    return frame;
}

static mp_obj_t webcam_frame(void) {
    return mp_obj_new_memoryview('B', sizeof(frame), frame);
}
static MP_DEFINE_CONST_FUN_OBJ_0(webcam_frame_obj, webcam_frame);

static const mp_rom_map_elem_t webcam_globals[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR__webcam) },
    { MP_ROM_QSTR(MP_QSTR_frame), MP_ROM_PTR(&webcam_frame_obj) },
};
static MP_DEFINE_CONST_DICT(webcam_globals_dict, webcam_globals);

const mp_obj_module_t webcam_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&webcam_globals_dict,
};
MP_REGISTER_MODULE(MP_QSTR__webcam, webcam_module);
