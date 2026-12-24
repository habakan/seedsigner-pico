# The board the Pico's pins go to: Rev E of pico-lcd-cam-carrier, or a directory here (pico/Makefile's CARRIER)
set(CARRIER $ENV{CARRIER})
set(CARRIER_DIR ${CMAKE_CURRENT_LIST_DIR}/${CARRIER})
include(${CMAKE_CURRENT_LIST_DIR}/bitwasm/micropython.cmake)
if(NOT SIGNER STREQUAL "wally")  # which has bitwasm/wally/psbt.c in place of parser.wasm
  include(${CMAKE_CURRENT_LIST_DIR}/wamr/micropython.cmake)
endif()
include(${CMAKE_CURRENT_LIST_DIR}/camera/micropython.cmake)
# micropython-pil's _gfx on the ST7789, with the pins in the camera directory's board_pins.h
set(GFX_DIR ${CMAKE_CURRENT_LIST_DIR}/../third_party/micropython-pil/cmod/gfx)
if(CARRIER STREQUAL "waveshare_touch_lcd_2")
  add_library(usermod_gfx INTERFACE)
  target_sources(usermod_gfx INTERFACE ${GFX_DIR}/gfx.c ${GFX_DIR}/qrcodegen.c ${CARRIER_DIR}/display.c)
  target_include_directories(usermod_gfx INTERFACE ${GFX_DIR} ${CARRIER_DIR})
  target_link_libraries(usermod_gfx INTERFACE hardware_spi hardware_gpio hardware_i2c pico_time)
  target_link_libraries(usermod INTERFACE usermod_gfx)
else()
  set(GFX_BOARD_DIR ${CMAKE_CURRENT_LIST_DIR}/camera)
  include(${GFX_DIR}/micropython.cmake)
endif()

# Double floats: BC-UR's fountain decoder picks mixed fragments with a double-precision alias sampler,
# and single precision picks others, so an animated UR PSBT never completes. Applies to the firmware
target_compile_definitions(usermod INTERFACE MICROPY_FLOAT_IMPL=MICROPY_FLOAT_IMPL_DOUBLE)
