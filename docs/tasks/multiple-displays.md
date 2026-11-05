# Several displays on one device

**Status:** built on `feat/multiple-displays` (2026-11-05), here, in anydeck
and in the keyboard repository; not yet tried on a device.
**Next step:** flash the keypad and look at its display - the list under
"On a device" below. Then two displays on one test device.

## Why it works on paper

- **USB:** about 64 KB/s, one 64 byte packet per millisecond, shared by all
  displays. Enough for 2 to 4 small displays with mostly still content,
  because anydeck only sends what changed - a moved, faded or refilled piece
  is one packet. Not enough for video or full-screen animation on several at
  once.
- **SPI:** 40 MHz is about 5 MB/s, some 80 times the USB rate: one bus for
  several panels, each with its own CS pin (and its own backlight pin where
  it is to dim on its own).
- **Memory:** a frame buffer of width x height x 2 bytes per display (134 KB
  for 280 x 240) plus the pieces - with 2 MB PSRAM 3 to 4 displays of that
  size.
- **Contract:** already there. The capability report has an entry per display
  and the device info counts them; packets 0x04 and 0x06 to 0x09 name the
  display. anydeck sends per display (backend `utils/outputs/piece_link.py`),
  never tried with two.
- **Not per display:** 0x03 "show" carries no display number, and making
  every display's changes appear at once is fine. 0x05 "own screen" now does
  (below).

## Plan

1. **LovyanGFX instead of TFT_eSPI.** Configured at run time, so the pins and
   the driver go into `DisplayConfig` like every other part's pins; made for
   several panels on one bus, different ones too. TFT_eSPI drives one panel
   per firmware, and two would need the CS pins switched by hand behind its
   back.
2. Re-test the keypad's display completely: init, rotation, the CGRAM offset
   of the 240 x 280 panel, colours, backlight, the boot screen, the pieces.
3. More than one `Display` in `Device` (now: the second is left out), a
   capability entry each, the display number in the feed.
4. Two displays on one test device with anydeck: both drawn, brightness each,
   what a full picture on both costs.
5. **"Own screen" per display** (wanted, agreed 2026-10-21): 0x05 gets the
   display number as its payload, so anydeck can hand back one display and
   keep drawing on the other. A contract change on both sides; a device that
   reads no payload byte could take it as "all displays", which keeps older
   firmware working.

## What was built

- **LovyanGFX.** `DisplayConfig` names the controller (`Panel::kSt7789`,
  `kSt7735`, `kIli9341`, `kSt7796`, `kIli9488`, `kGc9a01`), the size as sold
  and the pins as printed on the module; no build flags. The panel sits
  centred in the controller's memory unless `offsetX`/`offsetY` say
  otherwise - for the keypad's 240 x 280 that is row 20, what TFT_eSPI worked
  out. ST7789 and GC9A01 are inverted by default (IPS), as TFT_eSPI did for
  every ST7789; the colour order is BGR, as TFT_eSPI chose for a panel with
  an offset. A module without CS gets SPI mode 3.
- **Buses.** Displays on the same clock and data pins share an SPI bus, each
  with its own CS; other pins take the next bus. SPI3 first, so the core's
  `SPI` object on SPI2 stays the sketch's - TFT_eSPI was on SPI3 too.
- **Up to four displays**, each with its own feed (inside `Display`, so a
  device without one carries none), own screen, brightness, sleep and room
  for kept pictures (the PSRAM share divided evenly). The boot screen runs on
  the first display that wants it; every feed is held until it ends, so the
  PC's first pictures appear together. The others fade in together.
- **0x05 with a display number**, `0xFF` for every display and every LED:
  reports are always 63 bytes, so a missing byte cannot mean "all". An LED
  matrix's number darkens that matrix alone. anydeck's piece and paint links
  send their own number; the LED mixer, stopping, sends `0xFF`.
- **The boot screen's wheel** is drawn by the library, smoothed, into a
  22 x 22 buffer: LovyanGFX has no smooth arc.
- **OLEDs** (2026-11-05, Jonathan bought one to try): `Panel::kSsd1306`
  (128 x 64, and 128 x 32 with its own setup) and `kSh1106` (128 x 64 in
  its 132 columns; LovyanGFX's SH110x is set up for the SH1107, so the
  library brings its own setup, laid out like LovyanGFX's SSD1306). Four
  pins without DC: I2C, port 1 first so `Wire` stays the sketch's, address
  0x3C or 0x3D found by trying. The capability entry says one bit, painted,
  dimmable and the light's colour - the bytes of anydeck's virtual OLED
  (`test/leds`). A `PaintedFeed` takes the painted rectangles and pushes the
  whole picture on "show"; LovyanGFX keeps the panel's copy and sends only
  what changed. Contrast dims it; brightness 0 switches it off. No status
  screen and no boot screen on an OLED.
- **Memory:** the keypad's firmware takes 1.7 KB more RAM and 17 KB more
  flash than with TFT_eSPI; a device without a display 12 KB less RAM.

## On a device

The keypad (`keyboard`, branch `feat/multiple-displays`):

1. The status screen at the start: in the middle, no stripe along an edge,
   colours right (cyan header, amber arrow), not a negative.
2. The boot screen: logo, name, the wheel turning smoothly.
3. anydeck draws: a page, a photo, a moved and a faded piece.
4. Brightness from anydeck, sleep after 5 minutes on the own screen.

The OLED (`examples/Oled`, pins to taste):

1. Found at its address, nothing in the serial log about it.
2. anydeck paints it: text sharp, grey dithered, not upside down (else
   `rotation = 2`), on SH1106 no stripe at the left or right edge (else
   `offsetX`).
3. Brightness from anydeck; 0 switches it off.

Two displays: `examples/TwoDisplays`, an ST7789 and a GC9A01 on one bus -
both drawn, brightness each, one handed back while the other keeps drawing.
