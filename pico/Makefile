# SeedSigner on MicroPython, with bitwasm-signer's signer linked natively (docs/pico.md).
#   make unix BITWASM_SIGNER=<bitwasm-signer checkout>   MicroPython's unix port, for the heap and the tests
BITWASM_SIGNER ?=
MPY_DIR := ../build/micropython
# urtypes as requirements.txt pins it, from the venv the tests use
URTYPES ?= $(shell ../.venv/bin/python -c "import os, urtypes; print(os.path.dirname(urtypes.__file__))")
WAMR_ROOT ?= $(BITWASM_SIGNER)/third_party/wasm-micro-runtime
OUT := ../build/pico
# arm for the Cortex-M33 cores, which secure boot needs (build-RPI_PICO2), or riscv for the Hazard3 cores
# (build-RPI_PICO2-RISCV); PICO_TOOLCHAIN_PATH is a GCC for that architecture
ARCH ?= arm
# The board: pico-lcd-cam-carrier Rev E by default, or waveshare_touch_lcd_2 (modules/), which builds beside it
CARRIER ?=
# The date MicroPython builds in, from the last commit, so a release builds to the same bytes on any day
SOURCE_DATE_EPOCH ?= $(shell git log -1 --format=%ct)
# UI languages frozen in besides English: by default those OpenSans covers. A CJK language brings a Noto font
# of 0.6 to 0.7 MB, so it goes in on its own: make rp2 LOCALES=ja (or ko, zh_Hans_CN)
LOCALES ?= ca cs de el es fr id it nl no pl pt_BR ru tr vi
BS = $(BITWASM_SIGNER)
# Whose PSBT parser, hashes, BIP32, BIP85, addresses, digests and libsecp256k1 are used: wally, libwally-core's, or
# bitwasm, bitwasm-signer's own, with its parser.wasm on WAMR. What to sign and the formats libwally lacks are the same
SIGNER ?= wally
WALLY_ROOT ?=
ifeq ($(filter wally bitwasm,$(SIGNER)),)
$(error SIGNER is wally or bitwasm, not "$(SIGNER)")
endif
BUILD_SUFFIX = $(if $(filter bitwasm,$(SIGNER)),-bitwasm)
SIGNER_SRC = $(addprefix $(BS)/, signer/wasm_main.c signer/core.c signer/bip39.c signer/seedqr.c signer/multisig.c \
  signer/cbor.c signer/secp_callbacks.c signer/multisig_cbor.c parser/c/src/tx.c)
OWN_SRC = $(addprefix $(BS)/, signer/address.c signer/bip32.c signer/sighash.c signer/bip85.c signer/ripemd160.c \
  signer/sha512.c signer/secp256k1_unity.c parser/c/src/sha256.c)
SIGNER_FLAGS = -Os -fPIC -DNDEBUG -Wno-unused-function -I$(BS)/signer -I$(BS)/parser/c/include \
  -DENABLE_MODULE_EXTRAKEYS=1 -DENABLE_MODULE_SCHNORRSIG=1 -DENABLE_MODULE_RECOVERY=1 -DECMULT_WINDOW_SIZE=2 \
  -DUSE_EXTERNAL_DEFAULT_CALLBACKS=1 -DCOMB_BLOCKS=2 -DCOMB_TEETH=5
OWN_FLAGS = $(SIGNER_FLAGS) -I$(BS)/third_party/secp256k1/include -I$(BS)/third_party/secp256k1/src
WALLY = $(abspath $(WALLY_ROOT))
WALLY_GLUE = $(abspath modules/bitwasm/wally)
WALLY_FLAGS = $(SIGNER_FLAGS) -I$(WALLY)/src/secp256k1/include
WALLY_LIB_FLAGS = $(WALLY_FLAGS) -DWALLY_ABI_NO_ELEMENTS -I$(WALLY_GLUE) -I$(WALLY)/include -I$(WALLY)/src/ccan \
  -I$(WALLY)/src -I$(WALLY)
# 64-bit pointers make libwally's structures about twice the Pico's
WALLY_HOST_FLAGS = -DWALLY_POOL_KB=200
NEED_SIGNER = test -n "$(BITWASM_SIGNER)" || { echo "set BITWASM_SIGNER to a bitwasm-signer checkout at the pinned commit"; exit 1; }
NEED_WALLY = test -f "$(WALLY_ROOT)/src/secp256k1/include/secp256k1.h" || \
  { echo "set WALLY_ROOT to a libwally-core checkout at the pinned commit, with its submodule, or SIGNER=bitwasm"; exit 1; }
NEEDS = @$(NEED_SIGNER)$(if $(filter wally,$(SIGNER)),; $(NEED_WALLY))

$(OUT)/unix/bitwasm/libsigner.a: $(SIGNER_SRC) $(OWN_SRC)
	@$(NEED_SIGNER)
	mkdir -p $(@D)/obj
	cd $(@D)/obj && $(CC) $(OWN_FLAGS) -c $(abspath $(SIGNER_SRC) $(OWN_SRC))
	rm -f $@ && ar rcs $@ $(@D)/obj/*.o

$(OUT)/unix/wally/libsigner.a: $(SIGNER_SRC) $(wildcard modules/bitwasm/wally/*)
	@$(NEED_SIGNER); $(NEED_WALLY)
	mkdir -p $(@D)/obj
	cd $(@D)/obj && $(CC) $(WALLY_FLAGS) -include $(WALLY_GLUE)/names.h -c $(abspath $(SIGNER_SRC)) && \
	  $(CC) $(WALLY_LIB_FLAGS) $(WALLY_HOST_FLAGS) -c $(WALLY_GLUE)/backend.c $(WALLY_GLUE)/psbt.c $(WALLY_GLUE)/wally.c
	rm -f $@ && ar rcs $@ $(@D)/obj/*.o

# Both signers on this machine, over random and bitwasm-signer's test data (its make vectors): equal, or a failure
VECTORS ?= $(BS)/parser/tests/vectors
check-signers: $(OUT)/unix/bitwasm/libsigner.a $(OUT)/unix/wally/libsigner.a
	for s in bitwasm wally; do $(CC) -shared -o $(OUT)/unix/$$s.so $(OUT)/unix/$$s/obj/*.o || exit 1; done
	../.venv/bin/python tests/signer_backends.py $(OUT)/unix/bitwasm.so $(OUT)/unix/wally.so $(VECTORS)
.PHONY: check-signers

unix: $(OUT)/unix/$(SIGNER)/libsigner.a
	$(MAKE) -C $(MPY_DIR)/ports/unix -j8 USER_C_MODULES=$(abspath modules) \
	  BITWASM_SIGNER=$(abspath $(BS)) SIGNER=$(SIGNER) BITWASM_SIGNER_LIB=$(abspath $(OUT)/unix/$(SIGNER)/libsigner.a) WAMR_ROOT=$(abspath $(WAMR_ROOT)) \
	  WAMR_LIB_DIR=$(abspath ../build/wamr)
.PHONY: unix

# SeedSigner's Python as MicroPython runs it: dataclasses expanded, then pico/lib and micropython-pil's PIL
# over the result. st7789_mpy.py, the Pi's viper-emitter display driver, is not the Pico's
PIL_DIR = third_party/micropython-pil
py:
	@test -f $(PIL_DIR)/PIL/Image.py || { echo "git submodule update --init pico/third_party/micropython-pil"; exit 1; }
	rm -rf $(OUT)/py
	python3 tools/to_micropython.py $(OUT)/py ../src/seedsigner ../src/bitwasm_signer $(URTYPES)
	cp -R lib/. $(OUT)/py/
	cp -R $(PIL_DIR)/PIL $(OUT)/py/ && rm -rf $(OUT)/py/PIL/_gfx_sim.py $(OUT)/py/PIL/__pycache__
	cp $(MPY_DIR)/lib/micropython-lib/python-stdlib/hmac/hmac.py \
	  $(MPY_DIR)/lib/micropython-lib/python-stdlib/base64/base64.py \
	  $(MPY_DIR)/lib/micropython-lib/python-stdlib/zlib/zlib.py \
	  $(MPY_DIR)/lib/micropython-lib/python-stdlib/datetime/datetime.py $(OUT)/py/
	cp $(MPY_DIR)/lib/micropython-lib/python-stdlib/os-path/os/path.py $(OUT)/py/os/
	rm $(OUT)/py/seedsigner/hardware/displays/st7789_mpy.py
	../.venv/bin/python tools/make_fonts.py $(OUT)/py/pil_fonts ../src/seedsigner/resources/fonts fonts_used.json $(LOCALES)
	../.venv/bin/python $(PIL_DIR)/tools/make_images.py $(OUT)/py/pil_images ../src/seedsigner/resources/img > /dev/null
	../.venv/bin/python tools/make_l10n.py $(OUT)/py/pico_l10n ../src/seedsigner/resources/seedsigner-translations/l10n $(LOCALES) > /dev/null
	printf 'NAME = "%s"\nFORK = "%s"\nSHORT_COMMIT_HASH = "%s"\n' "$$(git describe --tags --exact-match 2>/dev/null || git rev-parse --short HEAD)" \
	  "$$(git remote get-url origin | sed -E 's|.*[:/]([^/]+)/[^/]+$$|\1|')" "$$(git rev-parse --short HEAD)" > $(OUT)/py/pico_version.py
	$(if $(filter bitwasm,$(SIGNER)),python3 -c "import sys; print('PARSER = ' + repr(open(sys.argv[1], 'rb').read()))" \
	  ../src/seedsigner/resources/bitwasm/parser-no-ur.wasm > $(OUT)/py/bitwasm_modules.py)
.PHONY: py

# Every module as MicroPython bytecode, which also proves it parses
mpy: py
	rm -rf $(OUT)/mpy
	cd $(OUT)/py && find . -name '*.py' | while read f; do \
	  mkdir -p ../mpy/$$(dirname $$f) && $(abspath $(MPY_DIR))/mpy-cross/build/mpy-cross -o ../mpy/$${f%.py}.mpy $$f || exit 1; done
.PHONY: mpy

# MicroPython for the Pico 2's RISC-V cores; PICO_TOOLCHAIN_PATH is a RISC-V GCC. The fonts outgrow 1 MB of
# firmware, so it gets 3 MB and the filesystem 1 MB; passed in the environment so the port's CMAKE_ARGS stay
# MicroPython fixes the firmware needs (patches/), applied once to the checkout
patch:
	@for p in $(abspath patches)/*.patch; do \
	  git -C $(MPY_DIR) apply --reverse --check $$p 2>/dev/null || git -C $(MPY_DIR) apply $$p || exit 1; done
.PHONY: patch

rp2: py patch
	$(NEEDS)
	CARRIER=$(CARRIER) BITWASM_SIGNER=$(abspath $(BITWASM_SIGNER)) WAMR_ROOT=$(abspath $(WAMR_ROOT)) SIGNER=$(SIGNER) WALLY_ROOT=$(WALLY) \
	  CMAKE_ARGS=-DMICROPY_HW_FLASH_STORAGE_BYTES=1048576 $(MAKE) -C $(MPY_DIR)/ports/rp2 -j8 BOARD=RPI_PICO2 $(if $(filter riscv,$(ARCH)),BOARD_VARIANT=RISCV) \
	  BUILD=build-$(or $(CARRIER),RPI_PICO2$(if $(filter riscv,$(ARCH)),-RISCV))$(BUILD_SUFFIX) \
	  USER_C_MODULES=$(abspath modules/micropython.cmake) FROZEN_MANIFEST=$(abspath manifest.py)
.PHONY: rp2

# The release build (pico/release): Arm only, no USB, boot.py and main.py frozen in; flashed in BOOTSEL mode
RELEASE_BUILD = build-SEEDSIGNER_PICO2$(if $(CARRIER),-$(CARRIER))$(BUILD_SUFFIX)
rp2-release: py patch
	$(NEEDS)
	CARRIER=$(CARRIER) BITWASM_SIGNER=$(abspath $(BITWASM_SIGNER)) WAMR_ROOT=$(abspath $(WAMR_ROOT)) SIGNER=$(SIGNER) WALLY_ROOT=$(WALLY) SOURCE_DATE_EPOCH=$(SOURCE_DATE_EPOCH) \
	  CMAKE_ARGS=-DMICROPY_HW_FLASH_STORAGE_BYTES=1048576 $(MAKE) -C $(MPY_DIR)/ports/rp2 -j8 BOARD_DIR=$(abspath release/SEEDSIGNER_PICO2) BUILD=$(RELEASE_BUILD) \
	  USER_C_MODULES=$(abspath modules/micropython.cmake) FROZEN_MANIFEST=$(abspath manifest_release.py)
.PHONY: rp2-release

# rp2-release signed with KEY, a secp256k1 key (.pem), into $(OUT)/firmware-signed.uf2. The signature is a block
# added at the end, so the rest is rp2-release's own bytes; otp.json holds the key's hash secure boot would check
RELEASE_ELF = $(MPY_DIR)/ports/rp2/$(RELEASE_BUILD)/firmware.elf
# A secured chip refuses a lower ROLLBACK than it has booted, counted in OTP's DEFAULT_BOOT_VERSION0/1 (0 to 47);
# --clear has the bootrom zero all of SRAM, stacks included, where the runtime zeroes only .bss (and the heap in it)
ROLLBACK ?= 1
rp2-release-signed: rp2-release
	@test -n "$(KEY)" || { echo "set KEY to the signing key (.pem)"; exit 1; }
	picotool seal --quiet --sign --clear $(RELEASE_ELF) $(OUT)/firmware-signed.elf $(KEY) $(OUT)/otp.json \
	  --rollback $(ROLLBACK) 0x4e 0x51
	picotool uf2 convert $(OUT)/firmware-signed.elf $(OUT)/firmware-signed.uf2
.PHONY: rp2-release-signed

# The one file the device's filesystem needs: everything else is frozen into the firmware. It starts
# SeedSigner; `import selftest` at the REPL checks the seed and PSBT code instead
device-install:
	printf 'import pico_boot\nfrom seedsigner.controller import Controller\nController.get_instance().start()\n' > $(OUT)/main.py
	mpremote connect $(PORT) cp $(OUT)/main.py :main.py
.PHONY: device-install

# The same with buttons pressed and the screen read over USB serial (pico/lib/RPi/GPIO.py, tests/drive.py):
# for development only, since a signer should take no input but its own buttons and camera
device-install-dev:
	printf 'import pico_boot\nimport RPi.GPIO\nRPi.GPIO.serial_keys = True\nfrom seedsigner.controller import Controller\nController.get_instance().start()\n' > $(OUT)/main.py
	mpremote connect $(PORT) cp $(OUT)/main.py :main.py
.PHONY: device-install-dev

# The device without the device: the unix port with SeedSigner frozen in and micropython-pil's _gfx drawing to no
# display, for pico/tests/sim_main.py (psbt_flow.py sim). Linux only: on macOS the port crashed in SeedSigner's threads
sim: py patch $(OUT)/unix/$(SIGNER)/libsigner.a
	$(MAKE) -C $(MPY_DIR)/ports/unix -j8 BUILD=build-sim MICROPY_PY_THREAD_GIL=1 FROZEN_MANIFEST=$(abspath manifest_sim.py) \
	  USER_C_MODULES="$(abspath modules) $(abspath $(PIL_DIR)/cmod)" BITWASM_SIGNER=$(abspath $(BS)) \
	  SIGNER=$(SIGNER) BITWASM_SIGNER_LIB=$(abspath $(OUT)/unix/$(SIGNER)/libsigner.a) WAMR_ROOT=$(abspath $(WAMR_ROOT)) WAMR_LIB_DIR=$(abspath ../build/wamr)
.PHONY: sim

# Run a script on the device with the modules mounted from the host: make device-smoke PORT=/dev/cu.usbmodem...
device-%:
	mpremote connect $(PORT) mount $(OUT)/mpy run tests/$*.py
