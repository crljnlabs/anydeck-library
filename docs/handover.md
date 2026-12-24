# Handover: extracting the library from the keypad firmware

**Status:** library done and built; the keypad firmware (`keyboard`, branch
`feature/input-and-display`) runs on it and builds clean. Not yet on the
device.
**Next step:** Jonathan flashes the keypad and checks it as before (see "Test
on the device" below). On GitHub since 7c29ce1. The round after it - sleep
and the boot screen - is docs/tasks/sleep-and-boot-screen.md. LEDs (anydeck's
task 15, stage 5) are docs/tasks/leds.md, on branch `feat/leds`.

## The task

Everything the device contract asks of a device (anydeck's
`docs/device-protocol.md`) moves out of the keypad firmware
(`../keyboard`) into this library, so anybody can build an anydeck device by
configuring parts instead of writing protocol code. The keypad then becomes a
short configuration on top of it and must behave as before. Built with
PlatformIO, not flashed: Jonathan tests on the device.

## Decisions

- **Parts go into the device's constructor, not into `setup()`.** The PC reads
  the report descriptor at plug-in, and the Arduino core starts USB in
  `app_main`, before `setup()` runs. So the descriptor has to be complete by
  then: `Anydeck device(identity, key1, ..., knob, screen);` as a global.
- **Names and ids in code, not in build flags.** The core's `USB` object takes
  them up to `USB.begin()`, but a global constructor may run before `USB`'s
  own, which would overwrite them. The library hands them over in an ESP-IDF
  startup step of the secondary stage, which runs after every global
  constructor and before `app_main`. Checked in the keypad's ELF:
  `start_cpu0` runs the core stage, then the constructors, then the secondary
  stage, then `esp_startup_start_app`.
- **The display stays on TFT_eSPI**, configured by build flags as before. Its
  pins and driver are compile-time settings; a runtime-configured driver
  (LovyanGFX) would move them into code but changes the tested display path.
- **The descriptor is generated** from the parts, and for six keys plus one
  encoder with a button and one display it is byte for byte the keypad's old
  one (checked by `test/descriptor`).
- **Fast buttons** are stored under namespace `anydeck`, key `fast-buttons`,
  as bytes. The keypad stored one byte under `keypad`; after the first flash
  every button starts as normal once.

## Progress

- [x] library: device, keys, rotary encoder, display, display feed, status
      screen, HID, fast buttons, serial report
- [x] untested parts: toggle switch, potentiometer, fader
- [x] descriptor check against the keypad's old bytes: identical, 120 bytes
- [x] keypad firmware on the library, `pio run` clean, no warnings; the
      stress build (`ANYDECK_USB_STRESS=1`) too
- [x] the names' init step is in the ELF's init table, and `start_cpu0` still
      runs it after the constructors and before the app
- [x] examples build (`pio ci`), Knobs also without any TFT_eSPI flags
- [x] README
- [ ] on the device: everything below

## Test on the device

1. Flash: `python3 scripts/flash.py` in `keyboard`.
2. The display glows dimly, then the boot screen plays (see
   docs/tasks/sleep-and-boot-screen.md); without anydeck the waiting screen
   follows: the logo, the wheel still turning, and "Es konnte keine
   Verbindung aufgebaut werden". With anydeck running and the device claimed
   but no screen set up for it, it says "Anydeck verbunden" instead.
3. anydeck finds "crljn-board" by "crljn.labs" as the same device as before
   (same serial number), with six keys and one encoder.
4. Keys and knob reach anydeck; clockwise counts up.
5. The fast-buttons setting starts as "normal" once (new place in flash);
   set it again, unplug, plug in: it stays.
6. anydeck draws on the display, dims it, and hands it back.
7. Serial monitor: "anydeck ready: 6 keys, 1 encoders, ..." and the report
   every 10 s.

## Declaring LEDs

Since `feat/leds` a device takes LEDs as parts, like keys: declared as
globals with their pins, handed to the device's constructor. The README's
"LEDs" section has every option; in short:

```cpp
anydeck::Ws2812 ring({.pin = 4, .count = 12, .shape = anydeck::LedShape::kRing});
anydeck::Ws2812 strip({.pin = 5, .count = 30});               // GRB; .white = true for RGBW
anydeck::BoardLed board;                                      // the board's own WS2812
anydeck::Max7219Matrix matrix({.dataPin = 11, .clockPin = 12, .csPin = 10, .modules = 4});
anydeck::Ws2812Matrix panel({.pin = 6, .width = 16, .height = 16});
anydeck::Lamp lamp(13, anydeck::Lamp::kDimmable);
anydeck::RgbLamp mood(15, 16, 17);
anydeck::PowerSource power({.kind = anydeck::PowerKind::kSupply, .milliamps = 4000});

Anydeck device(identity, key1, ring, strip, matrix, lamp, mood, power);
```

- Groups (`0x05` entries), matrices (display entries after the device's own
  display) and lamps (output reports 0x02 on) are numbered in the order
  given, each kind on its own.
- What the LEDs may draw comes from the `PowerSource` - USB 500 mA without
  one, less 100 mA for the board - and the library dims them evenly when
  they would draw more, and says so in input report 0x12.
- `test/leds` checks the entries, the pages, the packets, the painting and
  the dimming on the Mac; the command is at the top of the file.

## Places

- `part.at(column, row, {.width, .height, .turns})` wraps a part where it is
  handed to `Device`; `Places` writes capability entries `0x07` from it, after
  all others. The protocol is section 5 of anydeck's `docs/device-protocol.md`.
- A part is named there as anydeck names it: by its report id and usage, with
  the `#n` where two share both. `Places` asks the same `Layout` the report
  descriptor is made from, so the two cannot drift apart.
- The capability buffer is 960 bytes. The largest device the library can be,
  with a size on every part, does not fit its places in 16 pages; what is left
  out is counted and said on serial.
- `test/places` checks the entries and writes the bytes that anydeck's
  `backend/tests/test_places.py` reads with its own reader. Whoever changes the
  entry copies them over again.

## Follow-ups

- anydeck's `docs/device-protocol.md` names the stress build
  `KEYPAD_USB_STRESS=1`; it is `ANYDECK_USB_STRESS=1` now and lives in the
  library.
- A runtime-configured display driver (LovyanGFX) would put the display's
  pins into code too.
- The untested parts need a device each.
