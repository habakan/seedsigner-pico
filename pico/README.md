# SeedSigner on the Raspberry Pi Pico 2

SeedSigner's own Python, its controller, views and models, running on an RP2350 under MicroPython 1.29,
with a 240x240 ST7789 screen, a DVP camera, a joystick and three keys. The flows are upstream's: the
same screens, in the same order, from the same source. What changes is underneath them.

This is a working fork, not a proposal to merge. It is here to show that the RP2350's 520 KB is enough
for SeedSigner with a live camera preview, which [SeedSigner#244](https://github.com/SeedSigner/seedsigner/issues/244)
doubted for the RP2040, and to show one way of getting there.

To put it on a board without building anything, see [docs/pico-install.md](../docs/pico-install.md): Waveshare's
RP2350-Touch-LCD-2-C and one file to copy.

## What works

On the device, with nothing but the buttons and the camera:

- New seeds from a camera image (upstream's 50 preview frames and a final image) or from dice; 12 or 24
  words entered on the keyboard; SeedQR and CompactSeedQR, read and shown; BIP39 passphrases.
- Xpub export as an animated or static QR, the address explorer, address verification, BIP85 child seeds,
  message signing.
- PSBTs scanned as animated UR, reviewed on upstream's screens (overview, inputs, outputs, change, fee)
  and signed: P2WPKH, P2SH-P2WPKH, P2TR, P2PKH, and P2WSH, P2SH-P2WSH and P2SH multisig, P2WSH change
  verified against a registered descriptor. A 25 KB PSBT of ten inputs and 200 outputs signs.
- The UI in English and 15 more languages (one CJK language per build).

Checked against other software, not only against itself:

- A Sparrow wallet on signet, made from the device's xpub, built a spend that the device signed through
  the camera; Sparrow read the signed QR back and broadcast it
  ([43980b4e…](https://mempool.space/signet/tx/43980b4e4e75da68c2f9181fea3864603cc0d145885d42072cfa7c5d3e403a1a)).
- `pico/tests/regtest.py`: Bitcoin Core funds P2WPKH and P2TR, P2PKH, and 2-of-3 P2SH-P2WSH and P2SH;
  the device signs each, the signed QR is read off its screen, and Core finalizes and mines it.
- `pico/tests/psbt_flow.py`: each signed PSBT is the same bytes upstream SeedSigner produces from the
  same PSBT (P2TR differs by design: the signature stays a `tap_key_sig`).
- `pico/tests/seed_flow.py`: a seed made from the camera is read back from its SeedQR and its xpub QR;
  the words are a valid mnemonic whose xpub, derived on the host, is the one the device shows.
- Without the device: `make -C pico sim` builds the same Python into MicroPython's unix port (Linux), where
  `psbt_flow.py sim` drives the same screens ([docs/pico.md](../docs/pico.md#without-the-device)).

## Measured

RP2350 at 150 MHz, MicroPython 1.29, measured on the RISC-V cores. The Arm build, now the default, has the
same heap and signs a PSBT about 25% faster (0.42 s against 0.56 s for the self-test's).

| | |
|---|---:|
| GC heap / free on the main menu / free through a PSBT review | 249 KB / 85 KB / 53-72 KB |
| static RAM / of it, the PSBT parser's pool, lent to the camera and QR reader while scanning | about 245 KB / 110 KB |
| firmware (SeedSigner and 15 languages frozen in) / flash | 2.3 MB / 4 MB |
| reading one QR frame | 0.33-0.44 s |
| a 21-frame animated UR PSBT, from Scan to the review | 15-33 s |
| seed from mnemonic (PBKDF2) / one address | 0.55 s / 27 ms |
| 50 camera frames for a new seed | 19 s |

There is no framebuffer: screens are drawn 40 rows at a time, and the camera's 320x240 frame lives in
memory the PSBT parser does not need while a code is being scanned.

## How it differs from upstream's MicroPython port

Upstream is porting SeedSigner to MicroPython on the ESP32-P4
([seedsigner-micropython-builder](https://github.com/kdmukai/seedsigner-micropython-builder)). The two
went different ways because the boards are different:

| | upstream (ESP32-P4) | this fork (RP2350) |
|---|---|---|
| memory | PSRAM | 520 KB SRAM, no PSRAM |
| screens | native LVGL screens behind a JSON screen contract | upstream's PIL screens, on a small PIL written for the Pico ([micropython-pil](https://github.com/habakan/micropython-pil), drawing in C) |
| keys and PSBTs | embit, with C modules for secp256k1 and hashing | [libwally-core](https://github.com/ElementsProject/libwally-core) under [bitwasm-signer](https://github.com/habakan/bitwasm-signer)'s C signer, or [bitwasm-signer's own code](#libwally-or-bitwasm-signers-own-code) |
| UR | cUR, in C | upstream's pure-Python ur2, with the heap in mind |
| QR reading | | a Rust reader on the camera frame, in C |

The signer is the larger difference. Stock MicroPython has no SHA-512, PBKDF2 or secp256k1, and the
RP2350 has no room for a second copy of what a PSBT parse holds. bitwasm-signer keeps every key inside
one C module whose review of a PSBT is checked against Bitcoin Core, and parses the PSBT, the one input
an attacker controls, inside a WebAssembly sandbox. embit itself was tried on the RP2350, with C modules for
its crypto: it ran out of heap on a two-input PSBT, where this build signs 25 KB ones (`docs/pico.md`,
"Why not embit").

## What changed in SeedSigner's source

Kept apart so upstream's changes can still be merged in:

1. **embit replaced by bitwasm-signer**: `helpers/bitwasm.py`, `helpers/wallet.py`, `models/psbt_wasm.py`
   and the places that called embit. On CPython the test suite runs both and compares: every PSBT parse
   in upstream's tests is repeated with the wasm parser, and what the views read must agree.
2. **MicroPython portability**: no regex features MicroPython lacks, no f-strings it cannot parse, fewer
   allocations late in a flow. Small, and harmless on the Pi.
3. **Pico-only**, under `pico/`: the PIL, the display, camera, parser and signer modules, MicroPython
   patches, build tools, and `pico/lib/pico_boot.py`, which adjusts upstream's classes at boot rather
   than editing them (a heap-bounded UR decoder, the camera preview drawn between reads, no SD card
   notice).

Of upstream's tests, four expect what the signer refuses (two malformed PSBTs, a PSBT this seed has
already signed, an OP_RETURN over 80 bytes); they are marked in `tests/conftest.py` with their reasons.

## Limits

- One core runs SeedSigner's threads; the camera preview is grey.
- No Hindi, Thai, Persian or Arabic (MicroPython has no text shaping), and one CJK language per build.
- Addresses and message signing only on the standard paths; Electrum seeds only as single sig.
- The heap is the risk: some screens have little to spare. A 25 KB PSBT scans from a looping animated QR,
  but the UR decoder still drops a few parts on the way; the development build logs them.

## Build one

The firmware is set up for [pico-lcd-cam-carrier](https://github.com/habakan/pico-lcd-cam-carrier) Rev E: a
Pico 2 H, Waveshare's 1.3inch LCD HAT and an OV7675 camera board (Arducam B0070) plugged into one board, no
soldering when it is ordered with its connectors fitted. A breadboard build and its pins are in
[docs/pico.md](../docs/pico.md#hardware).

The firmware builds on macOS (arm64) or Linux (x86_64) with git, CMake, [uv](https://docs.astral.sh/uv/) (for
Python 3.12, which the pinned Pillow needs) and [rustup](https://rustup.rs) (it installs the Rust that
`pico/modules/camera/qr_reader` pins). Everything else is fetched at a fixed version:

```sh
git clone https://github.com/habakan/seedsigner-pico && cd seedsigner-pico
git submodule update --init pico/third_party/micropython-pil src/seedsigner/resources/seedsigner-translations
uv venv -p 3.12 .venv && uv pip install -p .venv/bin/python -r requirements.txt
uv pip install -p .venv/bin/python mpremote babel==2.16.0 setuptools   # Babel's version shows in the .mo files
.venv/bin/python setup.py compile_catalog    # the translations' .mo files, which the build freezes in

# MicroPython 1.29.0, which the patches in pico/patches apply to
git clone --depth 1 -b v1.29.0 https://github.com/micropython/micropython build/micropython
make -C build/micropython/mpy-cross

# bitwasm-signer at the commit this build links; for SIGNER=bitwasm also make deps wamr-deps in it
git clone https://github.com/habakan/bitwasm-signer ../bitwasm-signer
git -C ../bitwasm-signer checkout --detach 5cd14a1

# libwally-core at the commit this build links, with its secp256k1; not needed with SIGNER=bitwasm
git clone https://github.com/ElementsProject/libwally-core ../libwally-core
(cd ../libwally-core && git checkout --detach d37ad98f && git submodule update --init src/secp256k1)

# Arm GNU Toolchain 14.2.Rel1 (arm-none-eabi), unpacked to ../arm-toolchain
# https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads
PICO_TOOLCHAIN_PATH=$PWD/../arm-toolchain make -C build/micropython/ports/rp2 BOARD=RPI_PICO2 submodules
make -C pico rp2 BITWASM_SIGNER=$PWD/../bitwasm-signer WALLY_ROOT=$PWD/../libwally-core \
  PICO_TOOLCHAIN_PATH=$PWD/../arm-toolchain
# or the RISC-V cores: ARCH=riscv with riscv-toolchain-16 from pico-sdk-tools v2.3.1-0
```

These paths have to be absolute. Keep the checkout's path short, too: MicroPython keeps each frozen module's
output path as a name of at most 255 bytes, and a deep directory fails with `name too long`.

To flash, hold BOOTSEL while plugging the Pico in and copy
`build/micropython/ports/rp2/build-RPI_PICO2/firmware.uf2` to the drive that appears. SeedSigner is
frozen into the firmware; the filesystem needs only the `main.py` that starts it, written once:

```sh
PATH=$PWD/.venv/bin:$PATH make -C pico device-install PORT=/dev/cu.usbmodem...   # /dev/ttyACM0 on Linux
```

After a reset the screen shows SeedSigner's main menu. If it stays blank, `mpremote connect <port> repl` and
`import selftest` check the seed and PSBT code without the screen.

### libwally, or bitwasm-signer's own code

`SIGNER` picks whose code handles keys and PSBTs, for every target here:

| | `SIGNER=wally` (default) | `SIGNER=bitwasm` |
|---|---|---|
| Parses the PSBT and writes the signed one | libwally-core | bitwasm-signer's `parser.wasm` |
| Hashes, PBKDF2, BIP32, BIP85, base58, bech32, sighashes | libwally-core | bitwasm-signer |
| libsecp256k1 | libwally-core's (secp256k1-zkp) | bitcoin-core's |
| The parser is kept from the keys | no: it is native code beside them | yes: it runs in WebAssembly, on WAMR |
| Seed from 12 words / `selftest`'s PSBT, on the board below | 1.8 s / 0.7 s | 0.6 s / 0.5 s |
| Needs, besides `BITWASM_SIGNER` | `WALLY_ROOT` | bitwasm-signer's `make deps wamr-deps` |
| Output directory | `build-RPI_PICO2` | `build-RPI_PICO2-bitwasm` |

The default is the library other wallets use and review. What it gives up is the sandbox: a memory error in the
parser, which reads what the camera scanned, could reach the seed, where `parser.wasm` can only touch its own memory.

libwally has no part in these, which are bitwasm-signer's in both: which inputs are ours to sign and which outputs are
change (`core.c`, which calls libsecp256k1 itself to sign), what of the parsed PSBT the signer gets
(`modules/bitwasm/wally/psbt.c`), mnemonics, SeedQR, dice, Electrum's seed version, descriptors and CBOR.

`_bitwasm.WALLY` at the REPL is 1 or 0. `make -C pico check-signers` (with `BITWASM_SIGNER`, `WALLY_ROOT` and
`BITWASM_SIGNER_LIBIWASM` as for pytest, and both signers' dependencies) builds both for the computer and fails on any
difference: keys, addresses, digests, signatures, what each reads from bitwasm-signer's test PSBTs and 20,000 broken
ones, and that libwally takes none the other refuses. libwally is the stricter on some, such as a public key that is
not on the curve. A PSBT may be 32 KB in both; libwally also needs 61 KB of memory to be enough for it, which it was
for every shape tried at that size.

A build directory from before this choice has to be deleted once: MicroPython keeps names from it.

### On Waveshare's RP2350-Touch-LCD-2-C

An experimental build for a board that needs no assembly: an RP2350A, a 240x320 touch screen and an OV5640 camera,
the hardware [Goldfish](https://github.com/getAlby/goldfish) runs on. SeedSigner has the top 240 rows, whose
buttons, menus and keyboards take taps, KEY1 to KEY3's among them. The 80 rows below are the joystick: left, up over
down, right, and press.

```sh
make -C pico rp2 CARRIER=waveshare_touch_lcd_2 BITWASM_SIGNER=... WALLY_ROOT=... PICO_TOOLCHAIN_PATH=...
```

The firmware is `build/micropython/ports/rp2/build-waveshare_touch_lcd_2/firmware.uf2`; flash it and install `main.py`
as above. `rp2-release` takes `CARRIER` too, and its build for this board needs nothing installed: to use one rather
than build it, follow [docs/pico-install.md](../docs/pico-install.md).

### Without USB, and signed

`make -C pico rp2-release` (same arguments) builds the firmware with no USB at all: `boot.py` and `main.py`
are frozen in (`pico/release`), so there is no REPL, raw REPL or file copy to run other code beside SeedSigner,
and the Pico shows up on a computer only in BOOTSEL mode. It mounts no filesystem either, so settings go back
to their defaults at every boot, as upstream's do without an SD card. It is the first step towards secure boot. Its output is
`build/micropython/ports/rp2/build-SEEDSIGNER_PICO2/firmware.uf2`; to go back, flash the development build in
BOOTSEL mode.

`make -C pico rp2-release-signed KEY=<secp256k1 .pem>` signs it with `picotool seal` into
`build/pico/firmware-signed.uf2`, and writes the key's hash to `build/pico/otp.json`. A Pico whose OTP is blank
runs it like any other; only one with that hash and secure boot burnt into its OTP checks the signature. That
cannot be undone, and such a Pico runs nothing that key has not signed, so read
[docs/pico-secure-boot.md](../docs/pico-secure-boot.md) first: for development or your own updates, don't burn it.
A secured Pico also refuses an image whose rollback version (`ROLLBACK`, 1 by default) is lower than the highest it
has booted, which it counts in OTP by itself, and every signed image has the bootrom clear all of SRAM before it
starts. The release builds to the same bytes from the same commit, dated by it, and the signature is a block added
at the end: a signed image is a build of its source, plus that block and the 4-byte link to it.

The bytes are those of Linux x86_64 with Arm's Linux toolchain package (its macOS package has other builds of
libc and libm). `pico/release/Dockerfile` is that environment; it builds a commit from a fresh clone into `out/`
with its SHA-256, and `THIRD-PARTY-NOTICES.txt`, the licenses of everything built into it:

```sh
docker build --platform linux/amd64 -t seedsigner-pico-release pico/release
docker run --rm --platform linux/amd64 -v "$PWD/out:/out" seedsigner-pico-release <commit>   # add waveshare_touch_lcd_2 for that board
```

## More

`docs/pico.md` is the engineering record: each stage, what MicroPython needed, how the RAM was found,
the parts and wiring ([Hardware](../docs/pico.md#hardware)), and how to build and flash.
