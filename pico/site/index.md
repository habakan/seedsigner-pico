---
sidebar: false
# Scrolling to a section moves the device beside it to that screen, played from Home (theme/Demo.vue)
demo:
  intro: []
  scan: ["press", "@PSBTSelectSeedView"]
  seed: ["press", "@PSBTSelectSeedView", "press", "@SeedFinalizeView"]
  overview: ["press", "@PSBTSelectSeedView", "press", "@SeedFinalizeView", "press", "@PSBTOverviewView"]
  math: ["press", "@PSBTSelectSeedView", "press", "@SeedFinalizeView", "press", "@PSBTOverviewView", "press", "@PSBTMathView"]
  recipient: ["press", "@PSBTSelectSeedView", "press", "@SeedFinalizeView", "press", "@PSBTOverviewView", "press", "@PSBTMathView", "press", "@PSBTAddressDetailsView"]
  change: ["press", "@PSBTSelectSeedView", "press", "@SeedFinalizeView", "press", "@PSBTOverviewView", "press", "@PSBTMathView", "press", "@PSBTAddressDetailsView", "press", "@PSBTChangeDetailsView"]
  approve: ["press", "@PSBTSelectSeedView", "press", "@SeedFinalizeView", "press", "@PSBTOverviewView", "press", "@PSBTMathView", "press", "@PSBTAddressDetailsView", "press", "@PSBTChangeDetailsView", "press", "@PSBTFinalizeView"]
  signed: ["press", "@PSBTSelectSeedView", "press", "@SeedFinalizeView", "press", "@PSBTOverviewView", "press", "@PSBTMathView", "press", "@PSBTAddressDetailsView", "press", "@PSBTChangeDetailsView", "press", "@PSBTFinalizeView", "press", "@PSBTSignedQRDisplayView"]
  seeds: ["right", "press", "@LoadSeedView"]
  tools: ["down", "press", "@ToolsMenuView"]
  settings: ["down", "right", "press", "@SettingsMenuView"]
---

# Signing a PSBT

SeedSigner signs bitcoin transactions offline: a wallet shows the transaction as a QR code, SeedSigner reads it
with its camera, shows what it spends, and answers with a QR code of the signed transaction.
This port runs SeedSigner's own Python on a Raspberry Pi Pico 2, and the device beside this text runs the same
build in your browser, drawn as the case of its [carrier board](https://github.com/habakan/pico-lcd-cam-carrier).

## The device beside this text {#intro}

It is not a mock-up. The firmware's frozen Python, micropython-pil's drawing code and bitwasm-signer's C signer
are built into MicroPython's WebAssembly port instead of its RP2350 one, and the PSBT parser runs in WAMR as on the
Pico. The screens are SeedSigner's, in the order SeedSigner shows them.

As you scroll, the device moves to the screen each section describes. With **Follow device**, use it yourself
and the text follows. Click the joystick's sides and middle and the three keys, or use the arrow keys, Enter,
and 1 2 3.

::: warning A demo
A browser tab is not an offline signer. The seed here is BIP39's test seed, which everyone knows.
Never enter a seed you use.
:::

The browser has no camera to point at a wallet yet: each scan reads a recorded one instead, the same frames the
tests feed the device. The first is a PSBT spending two P2WPKH inputs, the second the test seed's SeedQR.

## 1. Scan the PSBT {#scan}

From Home, **Scan** opens the camera. The wallet shows the PSBT as an animated QR code (UR, `crypto-psbt`), and
SeedSigner reads its frames, in any order, until it has the whole PSBT.

The PSBT carries no keys. SeedSigner next asks which seed to sign with.

## 2. Choose the seed {#seed}

SeedSigner keeps no seed once it is off. Each time, the seed is entered again: as words, or here, by scanning
its SeedQR.
SeedSigner shows the seed's fingerprint, `73c5da0a` for the test seed. Check that it is the one your wallet
expects before going on.

## 3. Overview {#overview}

The review starts with the amount sent and a diagram of where the inputs go: one recipient, the fee, and change
back to this seed.

## 4. Transaction math {#math}

The inputs' total, minus what goes to the recipient and to the fee, is the change:
200,001 − 99,550 − 900 = 99,551 sats.

## 5. Recipient {#recipient}

The address the 99,550 sats go to. Compare it with the one you meant to pay, on the device, not only in the wallet.

## 6. Change {#change}

An output counts as change only if SeedSigner derives the same address from this seed and the path the PSBT
gives. Here it does, so the change is shown as verified rather than as a second recipient.

## 7. Approve {#approve}

Nothing is signed until this screen. **Approve transaction** signs both inputs.

## 8. The signed PSBT {#signed}

The signed PSBT comes back as an animated QR code for the wallet to scan and broadcast.
Read off this page's screen, it is the same 381 bytes that upstream SeedSigner signs from the same PSBT and seed.

## Other screens {#menus}

The rest of SeedSigner is here too, though without a camera only some of it gets far.

### Seeds {#seeds}

With no seed loaded, Seeds goes straight to loading one, from a SeedQR or its words. A loaded seed can then
export its xpub, show its addresses or sign a message.

### Tools {#tools}

Make a new seed from dice or a camera image, calculate the last word of 12 or 24, explore a seed's
addresses or verify one.

### Settings {#settings}

Language, units, and the advanced and hardware options, as on SeedSigner.

## Differences from the device {#differences}

- **Camera**: recorded scans instead of a live camera.
- **Threads**: the page has one thread. SeedSigner's threads (spinners, animated QR codes) take turns on it,
  every few milliseconds and whenever one waits.
- **Memory**: the browser does not hold the build to the Pico's 520 KB. The numbers on the
  [project page](https://github.com/habakan/seedsigner-pico/blob/HEAD/pico/README.md#measured) are from the device.
