cmake_minimum_required(VERSION 3.13)
project(wamr_web C)

# WAMR 2.4.5's classic interpreter for the page, as the rp2 port's on the same platform layer. WAMR has no
# wasm32 target: X86_32 matches its pointer size, and the C invokeNative needs no assembly
set(WAMR_ROOT_DIR $ENV{WAMR_ROOT})
set(SHARED_PLATFORM_CONFIG ${CMAKE_CURRENT_LIST_DIR}/../../modules/wamr/platform/shared_platform.cmake)
set(WAMR_BUILD_PLATFORM rp2350)
set(WAMR_BUILD_TARGET X86_32)
set(WAMR_BUILD_INVOKE_NATIVE_GENERAL 1)
set(WAMR_BUILD_INTERP 1)
set(WAMR_BUILD_AOT 0)
set(WAMR_BUILD_FAST_INTERP 0)
set(WAMR_BUILD_LIBC_BUILTIN 0)
set(WAMR_BUILD_LIBC_WASI 0)
set(WAMR_BUILD_SIMD 0)
set(WAMR_BUILD_REF_TYPES 0)
set(WAMR_DISABLE_HW_BOUND_CHECK 1)
include(${WAMR_ROOT_DIR}/build-scripts/runtime_lib.cmake)
add_library(iwasm STATIC ${WAMR_RUNTIME_LIB_SOURCE})
target_compile_options(iwasm PRIVATE -Os -Wno-error)
# emscripten's libc already has the WASI types WAMR would define
target_compile_definitions(iwasm PRIVATE _PLATFORM_WASI_TYPES_H)
