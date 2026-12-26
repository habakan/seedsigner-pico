#!/bin/bash
# The release build of one commit from a fresh clone, as pico/README.md builds it, into /out with its SHA-256
set -euo pipefail
COMMIT=${1:?usage: build-release <commit> [carrier]}
# The board, as pico/Makefile's CARRIER: none for pico-lcd-cam-carrier Rev E, or waveshare_touch_lcd_2
CARRIER=${2:-}
mkdir -p /work && cd /work
git clone -q https://github.com/habakan/seedsigner-pico
cd seedsigner-pico && git checkout -q "$COMMIT"
git submodule update -q --init pico/third_party/micropython-pil src/seedsigner/resources/seedsigner-translations
uv venv -q -p 3.12.10 .venv && uv pip install -q -p .venv/bin/python -r requirements.txt
uv pip install -q -p .venv/bin/python mpremote babel==2.16.0 setuptools
.venv/bin/python setup.py -q compile_catalog
git clone -q --depth 1 -b v1.29.0 https://github.com/micropython/micropython build/micropython
# v1.29.0's commit, as a tag can be moved
test "$(git -C build/micropython rev-parse HEAD)" = 0fd6c573ea815774668bbb16b8e197c8822368b2
make -s -C build/micropython/mpy-cross
# bitwasm-signer at the commit pico/README.md pins
git clone -q https://github.com/habakan/bitwasm-signer ../bitwasm-signer
git -C ../bitwasm-signer checkout -q --detach 5cd14a1e166045a037c5585f5f24b813c6695e48
# libwally-core at the commit pico/README.md pins
git clone -q https://github.com/ElementsProject/libwally-core ../libwally-core
(cd ../libwally-core && git checkout -q --detach d37ad98f717f61890c728c2f7f403577f1d53346 && git submodule update -q --init src/secp256k1)
export PICO_TOOLCHAIN_PATH=/opt/arm-toolchain
make -s -C build/micropython/ports/rp2 BOARD=RPI_PICO2 submodules > /dev/null
make -C pico rp2-release CARRIER=$CARRIER BITWASM_SIGNER=$PWD/../bitwasm-signer WALLY_ROOT=$PWD/../libwally-core > /out/build.log 2>&1
B=build/micropython/ports/rp2/build-SEEDSIGNER_PICO2${CARRIER:+-$CARRIER}
cp $B/firmware.bin $B/firmware.elf $B/firmware.uf2 /out/
.venv/bin/python pico/release/notices.py build/micropython ../bitwasm-signer ../libwally-core > /out/THIRD-PARTY-NOTICES.txt
cd /out && sha256sum firmware.bin firmware.uf2 | tee SHA256SUMS
