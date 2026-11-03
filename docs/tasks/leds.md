# LEDs

**Status:** built on branch `feat/leds`; the examples build (`pio ci`, no
warnings) and `test/leds` and `test/descriptor` pass on the Mac. Nothing tried
on hardware.
**Next step:** Jonathan wires the parts of `examples/Leds` to a bare ESP32-S3
and goes through "Test on hardware" below.

anydeck's task 15 (`docs/tasks/15-leds.md` in anydeck), stage 5: the library
learns LEDs. The app side is built and tested against the contract in
anydeck's `docs/device-protocol.md` (sections 3, 4 "Input report 0x12", 5
"0x05 LED group" and display byte 15, 7 packets 0x10 to 0x12) and against its
virtual device; the keypad firmware stays as it is.

## What a sketch declares

Every LED part is declared like a key, its pins in the declaration, and handed
to the device's constructor (README, "LEDs"):

| Part | Declared with | Over the cable |
|---|---|---|
| `Ws2812` | pin, count, shape, start angle, direction, size, colour order, RGBW | capability entry `0x05`, packets `0x10`/`0x11` |
| `BoardLed` | nothing: the pin is the board definition's `PIN_RGB_LED` | a group of one |
| `Max7219Matrix` | DIN, CLK, CS, modules, module type, input side, rotation | display entry: one bit, painted, dimmable, LED dots, red |
| `Ws2812Matrix` | pin, width, height, rows or columns, snaking, start corner | display entry: RGB565, painted, LED dots |
| `Hub75Matrix` | panel size, chain, pins (or the library's defaults) | display entry: RGB565, painted, dimmable, LED dots |
| `Lamp` | pin; on and off, dimmable, active low | LED page Generic Indicator, an output report of its own |
| `RgbLamp` | three pins; common anode | RGB LED collection, red, green, blue channels |
| `PowerSource` | kind, mA, the board's share, voltage divider, INA219 pins | input report 0x12 |

Found on its own rather than declared: a matrix's width and height (from
the modules), the INA219's address (0x40 to 0x4F), the board LED's pin, the
colour kind of a group (RGB, or RGBW with `.white`), whether a group's
pictures need longer than 33 ms (from the LED count). A WS2812's count, order
and wiring cannot be read back over its data line, so they are declared.

## Decisions

- **Drivers behind two interfaces.** `LedGroup` keeps the buffer, the packets,
  the capability entry and the power estimate; a chip's driver only brings
  the chip up and writes the colours (`beginChip`, `writeChip`). `LedMatrix`
  the same for panels (`beginPanel`, `drawPanel`, `setPanelBrightness`). A
  new chip is a new class.
- **WS2812 through the core's RMT driver**, not FastLED: no dependency, and
  core 3's RMT sends in the background (`rmtWriteAsync`), so a 144-LED strip
  does not hold the loop for 4 ms. One RMT channel per group or WS2812
  matrix: four on an ESP32-S3. The bit buffer is in internal RAM, about
  100 bytes per LED.
- **MAX7219 bit by bit over three GPIOs**, not MD_MAX72XX or the SPI bus: no
  dependency, no fight with TFT_eSPI over the bus; a 32 x 8 picture is under
  a millisecond. The module types are MD_MAX72XX's (digits as rows, columns
  and rows reversed), not checked on a module.
- **HUB75 only with its library** (`__has_include`): the rest builds without
  it. Not built against it here - the library is not installed on this Mac.
- **Matrices are displays after the device's own**: the TFT display stays
  index 0, matrices count on from there. Packets naming a matrix go to it,
  anything else to the display feed as before; "show" and "own screen" go to
  both; data packets follow the last piece or paint.
- **The capability report pages** (entry `0x04`), split like anydeck's
  `capability.split`; the keypad's list is one page, byte for byte as before.
- **Lamps are output reports 0x02 onwards**, one each, so writing one changes
  no other; they light at once, not on "show".
- **The LEDs' share of the power**: what the source gives less
  `boardMilliamps` (default 100 mA). Report 0x12 says that share as "what the
  source allows" (bytes 6..7), so the limit in force and the device's own are
  the same number until anydeck sends another. USB: 400 mA for the LEDs.
- **Dimming**: one level for every counted LED, `limit x 255 / needed`; a
  measured current over the limit or a voltage under `lowMillivolts` takes it
  down an eighth per 100 ms, and it comes back by 8 steps per 100 ms once well
  within. Counted: groups and WS2812 matrices; a MAX7219 and a HUB75 limit
  their own current.
- **The brownout bit** stays in report 0x12 until anydeck has heard it - a
  report sent after anydeck spoke to the LEDs, or a GET_REPORT - then goes,
  so a limit raised again afterwards is not put back a second time. anydeck
  does not ask for report 0x12 when it opens a device; a report sent before
  that would be lost.
- **Report 0x12** goes out when the level, the reasons or the limit change, and
  for what the LEDs need alone at most every 250 ms: an effect changes it
  with every picture.
- **While the computer sleeps** every LED is dark - USB allows next to no
  current then - and lit again as it was when it wakes.

## Test on hardware

1. `examples/Leds` on a bare ESP32-S3, wired as its comment says. Serial:
   "anydeck ready: 1 keys, ..., 2 LED groups, 1 LED matrices, 1 lamps" and a
   "leds:" line every 10 s.
2. anydeck finds two groups (`leds/0` a ring of 12, `leds/1` a strip of 30),
   a 32 x 8 matrix with red dots and an RGB LED.
3. "Fest" red on the ring: every LED red, not green (colour order). LED 0 at
   the top, counting clockwise.
4. A white ring and a white strip: the LEDs dim, anydeck says "gedrosselt",
   the level in the serial line; measure the current - about 400 mA.
5. "Keine Grenze" in anydeck: full brightness (on a supply that can give it).
6. The matrix: a running text reads left to right, upright; brightness
   follows anydeck. If mirrored: another `.module`.
7. The RGB LED follows "LED einstellen".
8. anydeck quits: ring, strip and matrix go dark; the lamp keeps its colour.
9. The Mac sleeps: everything dark; wakes: as before.
10. With a voltage divider: pull the supply down (or load it) - the LEDs dim
    and anydeck shows the voltage.
11. Brownout: a white strip with "Keine Grenze" on USB until it restarts;
    anydeck puts the limit back and says so.
12. LED packets without a break while keys are pressed and the keypad's
    display gets pictures (contract section 7): nothing drops off the bus.

## Not done

- MAX7219 and HUB75 are not counted toward the LEDs' power.
- A brightness-only group (colour 2) has no driver yet; `LedGroup` takes it.
- More than one row of MAX7219 modules; a WS2812 matrix's rotation (its
  wiring flags cover the eight orientations).
