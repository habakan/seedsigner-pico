/* _wally: psbt.c for MicroPython, called as modwamr.c's Instance calls parser.wasm (pico/lib/bitwasm_signer/wamr.py).
 * A pointer comes back as an offset into memory() */
#include "py/obj.h"
#include "py/objarray.h"
#include "py/runtime.h"
#include "psbt_parser.h"

void *wally_pool(size_t *);
int wally_pool_lent(void);
extern size_t signer_wally_peak;

static size_t pool_size;

static mp_obj_t offset(void *p) {
    return mp_obj_new_int_from_uint((uintptr_t)p - (uintptr_t)wally_pool(&pool_size));
}
#define POINTER(name) \
    static mp_obj_t w_##name(void) { return offset(name()); } \
    static MP_DEFINE_CONST_FUN_OBJ_0(w_##name##_obj, w_##name)
POINTER(parser_input);
POINTER(parser_plan);
POINTER(parser_sigs);
POINTER(parser_nonces);
POINTER(parser_nonce_points);
POINTER(parser_output);

static mp_obj_t w_parser_input_cap(void) { return mp_obj_new_int_from_uint(parser_input_cap()); }
static MP_DEFINE_CONST_FUN_OBJ_0(w_parser_input_cap_obj, w_parser_input_cap);
static mp_obj_t w_parser_prevtx_off(mp_obj_t i) { return mp_obj_new_int_from_uint(parser_prevtx_off(mp_obj_get_int(i))); }
static MP_DEFINE_CONST_FUN_OBJ_1(w_parser_prevtx_off_obj, w_parser_prevtx_off);
static mp_obj_t w_parser_prevtx_len(mp_obj_t i) { return mp_obj_new_int_from_uint(parser_prevtx_len(mp_obj_get_int(i))); }
static MP_DEFINE_CONST_FUN_OBJ_1(w_parser_prevtx_len_obj, w_parser_prevtx_len);
static mp_obj_t w_parser_parse(mp_obj_t n, mp_obj_t fp) {
    return mp_obj_new_int(parser_parse(mp_obj_get_int_truncated(n), mp_obj_get_int_truncated(fp)));
}
static MP_DEFINE_CONST_FUN_OBJ_2(w_parser_parse_obj, w_parser_parse);
static mp_obj_t w_parser_finalize_trimmed(mp_obj_t n) { return mp_obj_new_int(parser_finalize_trimmed(mp_obj_get_int(n))); }
static MP_DEFINE_CONST_FUN_OBJ_1(w_parser_finalize_trimmed_obj, w_parser_finalize_trimmed);

static mp_obj_t alive(void) { return mp_obj_new_bool(!wally_pool_lent()); }
static MP_DEFINE_CONST_FUN_OBJ_0(alive_obj, alive);

static mp_obj_t memory(void) {
    if (wally_pool_lent()) mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("the camera has the parser's memory"));
    void *p = wally_pool(&pool_size);
    return mp_obj_new_bytearray_by_ref(pool_size, p);
}
static MP_DEFINE_CONST_FUN_OBJ_0(memory_obj, memory);

/* The most of its heap libwally has used, in bytes */
static mp_obj_t pool_info(void) { return mp_obj_new_int_from_uint(signer_wally_peak); }
static MP_DEFINE_CONST_FUN_OBJ_0(pool_info_obj, pool_info);

#define ENTRY(name) { MP_ROM_QSTR(MP_QSTR_##name), MP_ROM_PTR(&w_##name##_obj) }
static const mp_rom_map_elem_t globals[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR__wally) },
    { MP_ROM_QSTR(MP_QSTR_memory), MP_ROM_PTR(&memory_obj) },
    { MP_ROM_QSTR(MP_QSTR_alive), MP_ROM_PTR(&alive_obj) },
    { MP_ROM_QSTR(MP_QSTR_pool_info), MP_ROM_PTR(&pool_info_obj) },
    { MP_ROM_QSTR(MP_QSTR_parser_input), MP_ROM_PTR(&w_parser_input_obj) },
    { MP_ROM_QSTR(MP_QSTR_parser_input_cap), MP_ROM_PTR(&w_parser_input_cap_obj) },
    { MP_ROM_QSTR(MP_QSTR_parser_plan), MP_ROM_PTR(&w_parser_plan_obj) },
    { MP_ROM_QSTR(MP_QSTR_parser_sigs), MP_ROM_PTR(&w_parser_sigs_obj) },
    { MP_ROM_QSTR(MP_QSTR_parser_nonces), MP_ROM_PTR(&w_parser_nonces_obj) },
    { MP_ROM_QSTR(MP_QSTR_parser_nonce_points), MP_ROM_PTR(&w_parser_nonce_points_obj) },
    { MP_ROM_QSTR(MP_QSTR_parser_output), MP_ROM_PTR(&w_parser_output_obj) },
    { MP_ROM_QSTR(MP_QSTR_parser_prevtx_off), MP_ROM_PTR(&w_parser_prevtx_off_obj) },
    { MP_ROM_QSTR(MP_QSTR_parser_prevtx_len), MP_ROM_PTR(&w_parser_prevtx_len_obj) },
    { MP_ROM_QSTR(MP_QSTR_parser_parse), MP_ROM_PTR(&w_parser_parse_obj) },
    { MP_ROM_QSTR(MP_QSTR_parser_finalize_trimmed), MP_ROM_PTR(&w_parser_finalize_trimmed_obj) },
};
static MP_DEFINE_CONST_DICT(globals_dict, globals);

const mp_obj_module_t wally_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&globals_dict,
};
MP_REGISTER_MODULE(MP_QSTR__wally, wally_module);
