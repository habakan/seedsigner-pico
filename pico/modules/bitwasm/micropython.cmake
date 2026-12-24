# The native signer for the rp2 port. Its own library, so MicroPython's -Werror and warnings stay off
# bitwasm-signer's C, which builds with its own flags; BITWASM_SIGNER is a checkout at the pinned commit
set(BS $ENV{BITWASM_SIGNER})
if(NOT BS)
  message(FATAL_ERROR "set BITWASM_SIGNER to a bitwasm-signer checkout at the pinned commit")
endif()
# SIGNER, as pico/Makefile has it: whose hashes, keys, addresses and digests the signer's core.c uses
set(SIGNER $ENV{SIGNER})
set(SIGNER_SRC ${BS}/signer/wasm_main.c ${BS}/signer/core.c ${BS}/signer/bip39.c ${BS}/signer/seedqr.c
  ${BS}/signer/multisig.c ${BS}/signer/cbor.c ${BS}/signer/secp_callbacks.c ${BS}/signer/multisig_cbor.c
  ${BS}/parser/c/src/tx.c)
if(SIGNER STREQUAL "wally")
  set(WALLY $ENV{WALLY_ROOT})
  if(NOT EXISTS ${WALLY}/src/secp256k1/include)
    message(FATAL_ERROR "set WALLY_ROOT to a libwally-core checkout with its submodule, or SIGNER=bitwasm")
  endif()
  set(WALLY_GLUE ${CMAKE_CURRENT_LIST_DIR}/wally)
  add_library(bitwasm_signer STATIC ${SIGNER_SRC} ${WALLY_GLUE}/backend.c ${WALLY_GLUE}/psbt.c
    ${WALLY_GLUE}/wally.c)
  set_source_files_properties(${SIGNER_SRC} PROPERTIES COMPILE_OPTIONS "-include;${WALLY_GLUE}/names.h")
  # libwally's own directories only for the files that use them: its hash.h and config.h are common names
  set_source_files_properties(${WALLY_GLUE}/backend.c ${WALLY_GLUE}/psbt.c ${WALLY_GLUE}/wally.c PROPERTIES
    INCLUDE_DIRECTORIES "${WALLY_GLUE};${WALLY}/include;${WALLY}/src/ccan;${WALLY}/src;${WALLY}"
    COMPILE_DEFINITIONS WALLY_ABI_NO_ELEMENTS)
  set(SECP_INCLUDE ${WALLY}/src/secp256k1/include)
elseif(SIGNER STREQUAL "bitwasm")
  add_library(bitwasm_signer STATIC ${SIGNER_SRC} ${BS}/signer/address.c ${BS}/signer/bip32.c ${BS}/signer/sighash.c
    ${BS}/signer/bip85.c ${BS}/signer/ripemd160.c ${BS}/signer/sha512.c ${BS}/signer/secp256k1_unity.c
    ${BS}/parser/c/src/sha256.c)
  set(SECP_INCLUDE ${BS}/third_party/secp256k1/include ${BS}/third_party/secp256k1/src)
else()
  message(FATAL_ERROR "SIGNER is wally or bitwasm, not '${SIGNER}'")
endif()
target_include_directories(bitwasm_signer PRIVATE ${BS}/signer ${BS}/parser/c/include ${SECP_INCLUDE})
target_compile_definitions(bitwasm_signer PRIVATE NDEBUG ENABLE_MODULE_EXTRAKEYS=1 ENABLE_MODULE_SCHNORRSIG=1
  ENABLE_MODULE_RECOVERY=1 ECMULT_WINDOW_SIZE=2 USE_EXTERNAL_DEFAULT_CALLBACKS=1 COMB_BLOCKS=2 COMB_TEETH=5)
# -Os for libwally above all: at -O2 a BIP39 seed takes 8.9 s instead of 1.7 (its unrolled SHA-512, run from flash)
target_compile_options(bitwasm_signer PRIVATE -Os -Wno-unused-function -ffunction-sections -fdata-sections)

add_library(usermod_bitwasm INTERFACE)
target_sources(usermod_bitwasm INTERFACE ${CMAKE_CURRENT_LIST_DIR}/modbitwasm.c
  $<$<STREQUAL:${SIGNER},wally>:${WALLY_GLUE}/modwally.c>)
target_include_directories(usermod_bitwasm INTERFACE ${BS}/parser/c/include)
# prevtx_buf's size, which wasm_main.c keeps to itself: modbitwasm.c's views of it must not outrun it
file(STRINGS ${BS}/signer/wasm_main.c PREVTX_DEF REGEX "^#define PREVTX_MAX [0-9]+$")
if(NOT PREVTX_DEF)
  message(FATAL_ERROR "no #define PREVTX_MAX in ${BS}/signer/wasm_main.c")
endif()
string(REGEX REPLACE ".* " "" PREVTX_MAX "${PREVTX_DEF}")
target_compile_definitions(usermod_bitwasm INTERFACE BITWASM_PREVTX_MAX=${PREVTX_MAX}
  SIGNER_WALLY=$<STREQUAL:${SIGNER},wally>)
target_link_libraries(usermod_bitwasm INTERFACE bitwasm_signer)
target_link_libraries(usermod INTERFACE usermod_bitwasm)
