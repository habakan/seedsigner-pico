# Install SeedSigner on a touch screen board

This puts SeedSigner on Waveshare's RP2350-Touch-LCD-2-C, a board with a touch screen and a camera that needs no
soldering, wiring or case to run. You copy one file onto it; nothing has to be built.

<p align="center"><img src="img/pico-touch-board.jpg" width="280" alt="SeedSigner's main menu on the board's screen, with the touch joystick below it"></p>

The board signing a signet spend from Sparrow. Its network setting was left on mainnet, so it shows `bc1`
addresses; the coins are signet:

https://github.com/user-attachments/assets/0a3b8252-e9cb-4773-a586-2bb576ef7272

**Experimental.** This is an unofficial port, not made or endorsed by the SeedSigner project, and nobody has audited
it. Try it on signet or testnet first, and use it with small amounts only.

## What you need

| | |
|---|---|
| [Waveshare RP2350-Touch-LCD-2-C](https://www.waveshare.com/rp2350-touch-lcd-2.htm?sku=30718) (SKU 30718) | about $20. The -C bundle comes with the OV5640 camera this firmware drives. The base board (SKU 30711) has no camera |
| A USB-C cable that carries data | a charge-only cable powers the board but the computer won't see it |
| A computer | to copy the firmware once; it never has to be connected again to sign |

[Goldfish](https://github.com/getAlby/goldfish), another signer for the same board, keeps a
[list of resellers by region](https://github.com/getAlby/goldfish/blob/main/hardware/README.md#where-to-buy) and a
[printed case](https://github.com/getAlby/goldfish/tree/main/case) for it.

If the camera is not attached yet, plug its ribbon in while the board is unplugged.

## 1. Download

From the [releases](https://github.com/habakan/seedsigner-pico/releases), take the latest one made for the
RP2350-Touch-LCD-2: `firmware-touch-lcd-2.uf2` and `SHA256SUMS`. Check the file against the list:

```sh
shasum -a 256 -c SHA256SUMS --ignore-missing    # macOS; sha256sum on Linux
```

It should print `firmware-touch-lcd-2.uf2: OK`. On Windows, `certutil -hashfile firmware-touch-lcd-2.uf2 SHA256`
prints the hash to compare by eye.

## 2. Flash

1. With the board unplugged, hold its **BOOT** button and plug the USB-C cable in. Let go once it is in.
2. A drive called `RP2350` appears on the computer.
3. Copy `firmware-touch-lcd-2.uf2` onto it. The drive goes away and the board starts SeedSigner.

That is all. The firmware has no USB: once it runs, the board does not show up on the computer at all, and the
cable only powers it. To flash it again, go back to step 1.

The chip's bootloader, which step 1 starts, lives in its ROM and takes any file copied to it. When a seed is
loaded, power the board from a charger or a power bank rather than a computer you don't trust.

## 3. First start

SeedSigner's main menu fills the top of the screen. Below it, the strip of five keys is the joystick: left, up
above down, right, and press. Tap the buttons on the screen, or use the keys.

Check that:

- a tap on **Scan** opens the camera and its picture moves when you move the board;
- the keyboard takes taps: in **Seeds**, **Enter 12-word seed** shows it (back out with the left key).

Nothing is kept between starts: no seed, and no settings. Every start is on mainnet with the default settings, as
SeedSigner without an SD card.

## 4. Try it on signet with Sparrow

[Sparrow](https://sparrowwallet.com) builds and broadcasts the transactions, and the board reviews and signs them
over QR codes. These steps were followed on this release build, through a signed and broadcast signet spend. Start Sparrow on signet: **Tools → Restart In → Signet**.

On the board, at every start:

1. **Settings → Advanced → Bitcoin network → Testnet**. SeedSigner has no signet setting; testnet's addresses and
   keys are signet's too.
2. **Seeds**: scan a SeedQR, enter the words of a test seed, or make a new one (**Tools → New seed**). Write a new
   seed's words down: the board forgets them when it is unplugged.

Once, to set up the wallet:

3. On the board: **Seeds →** the seed's fingerprint **→ Export Xpub → Single Sig → Native Segwit → Sparrow**.
4. In Sparrow: **File → New Wallet**, give it a name, then **Airgapped Hardware Wallet → SeedSigner → Scan**, and
   show it the board's QR. **Apply**.
5. Get coins from a signet faucet to an address of that wallet (**Receive**). Before you do,
   **Scan** that address's QR on the board: it says whether the address belongs to its seed.

To spend:

6. In Sparrow: **Send**, fill in an address and an amount, **Create Transaction → Finalize Transaction for Signing →
   Show QR**.
7. On the board: **Scan**, and hold the camera up to Sparrow's QR until it is read. Check the amount, the address,
   the change and the fee on the board's own screens, not Sparrow's, then **Approve transaction**.
8. In Sparrow: **Scan QR**, and show it the signed QR on the board. **Broadcast Transaction**.

## Update

Flash the newer file the same way. Nothing is stored on the board, so there is nothing to back up or move first,
and an older version can be flashed back.

## Check what you install

Each release builds to the same bytes from its commit. To check one, rebuild it from the public source with Docker
on a Linux x86_64 machine. On Apple Silicon, Docker's emulated amd64 crashes the Rust compiler the camera's QR
reader needs, so the build fails there.

```sh
git clone https://github.com/habakan/seedsigner-pico && cd seedsigner-pico
docker build --platform linux/amd64 -t seedsigner-pico-release pico/release
docker run --rm --platform linux/amd64 -v "$PWD/out:/out" seedsigner-pico-release <commit> waveshare_touch_lcd_2
```

`<commit>` is the one the release names. The build prints the SHA-256 of `out/firmware.uf2`, which should be the
release's for `firmware-touch-lcd-2.uf2`. If it isn't, please
[open an issue](https://github.com/habakan/seedsigner-pico/issues) with both hashes and the build's output.

## Known limits

- **Touch.** SeedSigner's screens were drawn for buttons; taps work on them.
- **Ghost touches.** The touch panel can report taps down the middle of the screen (x around 120 to 133 of 240)
  with nothing touching it, and they can press whatever is there. They come and go, and a finger on the edge of
  the glass can set them off too. The board this was tested on does it, in a case or out of it, and
  others report the same on [another RP2350-Touch-LCD-2](https://github.com/getAlby/goldfish/issues/162) and on
  [two ESP32-S3 boards with the same panel](https://github.com/seanuleh/esp32-s3-touch-lcd-2-ghost-touch).
  The Goldfish board was replaced, and the new one works fine, so a board that does this may be defective.
  There is no fix in this firmware yet.
- **The screen's bottom rows** take no key: the panel reports their touches in the wrong place.
- **Large transactions.** A 25 KB PSBT (ten inputs, 200 outputs) has signed; scanning one that large takes a
  while, and the camera has to be held steady.
- What works, what doesn't and how it was tested are in [pico/README.md](../pico/README.md).
