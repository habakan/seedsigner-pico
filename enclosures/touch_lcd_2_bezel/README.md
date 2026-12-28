# Bezel for the Touch LCD 2 board

A printed frame that sits over the cover glass of the Waveshare RP2350-Touch-LCD-2 and keeps fingers off its
edge. On that board a finger on the glass's edge can register a tap somewhere else on the screen
([install guide, known limits](../../docs/pico-install.md#known-limits)); a fingernail or a pen there rarely does,
so it comes from the finger's coupling near the edge, not from the glass bending. The frame puts 1.8 mm of
plastic between a finger and the border, which should make those taps rarer. It is not printed or tested yet.

![Case, board and bezel](bezel-fit.png)

It goes on top of [Goldfish's printed case](https://github.com/getAlby/goldfish/tree/main/case), which holds the
board; print that case too.

## Files

- `Bezel.stl`: the frame, for printing
- `bezel.gcad`: its model, in [gcad](https://github.com/v0l/gcad) 0.9.0
- `bezel-fit.gasm`: Goldfish's case, the board and the frame, with an interference check
- `print-plate.gasm`: the case and the frame laid out for one print, the frame face down; `gcad export print-plate.gasm plate.3mf`
- `goldfish/`: `case.gcad` and `board.gcad` from Goldfish at commit 1f3aa8b0, unchanged, under its MIT licence

```bash
gcad check bezel-fit.gasm                 # with the kit's camera
gcad check bezel-fit.gasm --set fd5640=1  # with the FD5640 module
gcad export bezel.gcad Bezel.stl
```

## Printing

Face down, the flat top on the bed, no supports. PLA works. The skirt walls are 1.2 mm.

## Fitting

Press the frame straight down over the case's top edge until it stops on the glass. It grips by friction:
if it is loose or too tight, change `c` (the gap round the case, 0.15 mm) and print again.

## Dimensions

- From Waveshare's [outline drawing](https://www.waveshare.com/img/devkit/RP2350-Touch-LCD-2/RP2350-Touch-LCD-2-details-size.jpg):
  the picture is 31.0 × 41.2 mm, 3.06 mm from each long edge of the glass, 7.51 mm from the end away from USB-C
  and 10.29 mm from the USB-C end (`aw`, `ah`, `ay`).
- The window is 0.4 mm larger than the picture on every side (`m`), so no row or column is covered, and its sides
  slope out at 30° (`dr`) so a finger reaches the outer keys.
- Under the frame, only a 1.2 mm band round the glass's edge (`band`) touches the glass, right over the case's
  rim, which carries the load. Elsewhere the frame stays 0.2 mm off the glass (`gap`), so it never presses on
  the screen (issue getAlby/goldfish#308 is what pressing on it can do).
- The skirt reaches 3.8 mm down the case (`sk`), and ends above the USB-C opening.
