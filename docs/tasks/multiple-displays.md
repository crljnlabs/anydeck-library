# Several displays on one device

**Status:** agreed for later (2026-10-21); nothing built.
**Next step:** once anydeck's first display branch is merged, a test branch:
the library on LovyanGFX, then two displays on one device.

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
- **Not per display:** 0x03 "show" and 0x05 "own screen" carry no display
  number. "Show" making every display's changes appear at once is fine.
  "Own screen" hands back all displays at once; a device cannot show its own
  screen on one display while anydeck draws on the other. Adding a display
  number to 0x05 would be a contract change.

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
