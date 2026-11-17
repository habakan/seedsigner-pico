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

Your wallet software (Sparrow, Nunchuk and others) builds the transaction. SeedSigner holds the key: it reads the
transaction from a QR code, shows you what it spends, and signs it only once you approve. The signed transaction
goes back to the wallet as another QR code.

This page walks through SeedSigner's side, one screen per section. The device beside it is the real firmware
running in your browser: as you scroll, it moves to the screen the section describes.
For the wallet's side, building the transaction and broadcasting it, see SeedSigner's
[Independent Custody Guide](https://seedsigner.com/seedsigner-independent-custody-guide/).

## Using this page {#intro}

- **Scroll** and the device follows the text. Switch to **Follow device** to use it yourself; the text then follows the device.
- **Controls:** click the arrows around the joystick or its middle, and the three keys on the right.
  On a keyboard: the arrow keys, Enter, and 1 2 3.
- **Back:** on most screens, left goes back to the previous screen.

::: warning A demo
A browser tab is not an offline signer. The seed here is BIP39's test seed, which everyone knows.
Never enter a seed you use.
:::

There is no camera here. Each scan reads a recorded QR code instead: first a transaction spending two
inputs, then the test seed.

## 1. Home: Scan {#scan}

**Do:** choose **Scan**, then point the camera at the QR code your wallet shows.

A transaction is too large for one QR code, so the wallet shows it as an animated one that cycles through
parts. SeedSigner reads the parts in any order and moves on once it has them all.

## 2. Select Signer {#seed}

SeedSigner forgets the seed when it is switched off, so it asks for it each time.

**Do:** choose **Scan a seed** and scan your SeedQR, or type the 12 or 24 words.

**Check:** the **fingerprint** on Finalize Seed (`73c5da0a` here) matches the one your wallet shows for this
key. A different fingerprint means a different seed, or a typo in it. Then choose **Done**.

## 3. Review Transaction {#overview}

The amount you are sending, and a diagram of where the money goes: here two inputs, one recipient, the fee, and
change back to you.

**Check:** the number of recipients is what you expect. An extra output you did not ask for is a reason to stop.

**Do:** choose **Review details**.

## 4. Transaction Math {#math}

What goes in, minus what is sent and the fee, is what comes back to you as change:
200,001 − 99,550 − 900 = 99,551 sats.

**Check:** the fee. It is paid to miners and cannot be recovered.

**Do:** choose **Review recipients**.

## 5. Will Send {#recipient}

The address the payment goes to, with its first and last characters in orange.

**Check:** the address against the one you meant to pay, from a source other than the wallet on your computer
(the invoice, the recipient). A compromised computer can show you one address and pay another; SeedSigner
shows the one in the transaction it signs.

**Do:** choose **Next**.

## 6. Your Change {#change}

The amount returning to you. **Address verified!** means SeedSigner worked the address out from your seed
itself, so the change really comes back to you.

**Check:** change you expected is here and not on Will Send. SeedSigner lists an output it cannot prove is
yours as a recipient.

**Do:** choose **Next**.

## 7. Sign Transaction {#approve}

Nothing has been signed yet. To stop here, go back with left, or turn the device off.

**Do:** choose **Approve transaction** to sign.

## 8. The signed transaction {#signed}

SeedSigner shows the signed transaction as an animated QR code.

**Do:** scan it with your wallet, which then broadcasts it. The key itself never left SeedSigner.

The transaction signed here is the same 381 bytes that upstream SeedSigner signs from the same transaction
and seed.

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

## How this page works {#how}

The device is not a mock-up. It runs the same firmware as
[SeedSigner on the Raspberry Pi Pico 2](https://github.com/habakan/seedsigner-pico): SeedSigner's own Python,
built for the browser with MicroPython's WebAssembly port, drawn as the case of its
[carrier board](https://github.com/habakan/pico-lcd-cam-carrier).

What differs from the device:

- **Camera:** recorded scans instead of a live camera.
- **Speed:** the screen is held to the device's drawing speed, but the browser computes faster than the Pico.
- **Memory:** the browser does not hold the build to the Pico's 520 KB. The
  [measured numbers](https://github.com/habakan/seedsigner-pico/blob/HEAD/pico/README.md#measured) are from the device.
