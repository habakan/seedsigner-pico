# The page's C: threads as fibers, micropython-pil's _gfx drawing to the canvas, and the webcam's frame
WEB_MOD_DIR := $(USERMOD_DIR)
GFX_DIR := $(WEB_MOD_DIR)/../../../third_party/micropython-pil/cmod/gfx
SRC_USERMOD_C += $(WEB_MOD_DIR)/mpthreadport.c $(WEB_MOD_DIR)/display_web.c $(WEB_MOD_DIR)/camera_web.c $(GFX_DIR)/gfx.c $(GFX_DIR)/qrcodegen.c
CFLAGS_USERMOD += -I$(GFX_DIR)
