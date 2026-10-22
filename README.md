# anydeck-library

Build a USB device that [anydeck](https://github.com/crljnlabs/anydeck)
understands - a keypad, a knob box, a screen - by naming its parts. The library
speaks anydeck's device contract (`docs/device-protocol.md` in the anydeck
repository); you write no protocol code.

```cpp
#include <Anydeck.h>

anydeck::Key play(7);
anydeck::Key next(6);
anydeck::RotaryEncoder volume(12, 13, 11);  // A, B, push button

Anydeck device({.manufacturer = "me", .product = "my-pad"}, play, next, volume);

void setup() { device.begin(); }
void loop() { device.loop(); }
```

Plug it in and anydeck finds two keys and an encoder that can be pressed.

## What the library does for you

- **USB identity:** manufacturer, product name, optional vendor and product
  id, and a serial number that is unique per unit (the chip's MAC address).
- **The report descriptor**, generated from your parts: every collection
  vendor-defined, so no operating system takes the device for a keyboard and
  nothing it sends types into a window; standard usages inside, so anydeck
  recognises each element.
- **Input report `0x01`:** keys, encoder clicks and turns, toggle switches and
  analog values, sent when something changes, and answered when the PC asks
  where everything stands.
- **The capability report `0x10`:** what the descriptor cannot say - the
  display, its size, rotation, corners and whether it dims.
- **Fast buttons, report `0x11`:** the PC picks, button by button, between
  normal debouncing and reporting the first edge at once. The device keeps the
  setting in flash.
- **The display, report `0x20`:** the PC sends pictures in pieces; the
  library assembles them, lays them over each other with their opacity and
  the share shown, and pushes what changed to the panel on "show". Brightness
  and "own screen" too. Photos come packed as QOI565 (about half the bytes),
  and the library keeps pictures the PC asks it to keep, so a page or a
  profile seen before comes back without its pixels.
- **A boot screen:** anydeck's web intro - the cap settling onto the stem,
  the key turning to face you, the name coming out - then a loading wheel
  until the PC's first picture.
- **The own screen:** until the PC draws, and whenever it hands the display
  back, the device shows a status screen of its own - or one you write.
- **Sleep:** the display goes dark after a while on the own screen, and the
  whole device turns frugal while the computer sleeps - woken by the computer,
  or waking it with a key.
- **A serial report** once a monitor is open: why the chip started, free
  memory, what the display feed refused.

## Parts

| Part | | Status |
|---|---|---|
| `anydeck::Key(pin)` | a button that comes back up | tested |
| `anydeck::RotaryEncoder(pinA, pinB, pinButton)` | quadrature encoder, push button optional (`RotaryEncoder::kNoButton`) | tested |
| `anydeck::Display(config)` | SPI display through TFT_eSPI | tested with an ST7789 |
| `anydeck::ToggleSwitch(pin)` | a switch that stays where it was put | **untested** |
| `anydeck::Potentiometer(pin)` | rotary potentiometer on an ADC pin, absolute dial | **untested** |
| `anydeck::Fader(pin)` | slide potentiometer on an ADC pin, absolute slider | **untested** |

Tested means: on the crljn keypad, six keys, one encoder and a 1.69" ST7789
panel, with anydeck on macOS. The untested parts follow the contract on paper
and compile; nobody has plugged one in yet.

Contacts - keys, toggle switches, an encoder's push button - short their pin
to GND; the library turns on the internal pull-up. An encoder that turns the
wrong way: swap `pinA` and `pinB`. `Key` and `ToggleSwitch` take a debounce
time as a second argument, 15 ms when left out.

Every part takes a callback for whatever the firmware does besides telling the
PC - an LED, a sound:

```cpp
play.onChange([](bool pressed) { digitalWrite(LED_BUILTIN, pressed); });
volume.onTurn([](int8_t direction, int32_t position) { /* ... */ });
volume.onButton([](bool pressed) { /* ... */ });
```

### Order and limits

Hand the device every part in its constructor. The order is the order of the
buttons anydeck sees: first the keys, then the encoders' clicks, then the
toggle switches, each kind in the order given. Change it and anydeck sees
different elements.

The device has to be a global, and the parts can only go into its
constructor, not into `setup()`: the Arduino core starts USB before `setup()`
runs, and the PC reads what the device is made of the moment it is plugged in.

One device takes up to 32 keys, 4 encoders, 16 toggle switches, 8
potentiometers and faders together, and one display. More are left out, and
the serial log says so.

## The display

TFT_eSPI is configured at compile time only, so the panel's **driver, SPI
pins, size and SPI speed are build flags** (below). What can change at run time
goes into the code:

```cpp
anydeck::Display screen({
    .rotation = 3,               // TFT_eSPI's setRotation()
    .backlightPin = 4,           // PWM, so the PC can dim it; -1 if it cannot
    .cornerRadius = 43,          // the glass's rounded corners, in pixels
    .physicalWidthTenthMm = 326, // the visible area after rotation, 0 = unknown
    .physicalHeightTenthMm = 279,
    .brightness = 220,           // faded in to at the start
    .fadeInMs = 400,
});
```

Two more settings, both optional:

```cpp
    .sleepAfterMs = 5 * 60 * 1000,  // dark after 5 min on the own screen; 0 = never
    .bootScreen = false,            // straight to the own screen
```

The display needs memory for one frame (width x height x 2 bytes) plus the
pieces the PC sends - PSRAM, which the library uses first. Without it the PC
cannot draw, and the serial log says so. Half the PSRAM, at most 1 MB, it
offers the PC for keeping pictures.

### Your own screen

The library's `StatusScreen` shows the keys held and the first encoder's
position. To show something else, derive from `anydeck::OwnScreen`:

```cpp
class Logo : public anydeck::OwnScreen {
 public:
  void begin(anydeck::Display& display) override {
    display.tft().fillScreen(TFT_BLACK);
    display.tft().drawString("hello", display.safeLeft(), display.safeTop(), 4);
  }
};
Logo logo;

void setup() {
  device.setOwnScreen(&logo);  // nullptr: dark
  device.begin();
}
```

`update()` is called on every loop pass while it is shown, and `onKey`,
`onEncoderTurn` and `onEncoderButton` whenever something happens.

### The boot screen

Plays at the start: the logo fades in, the cap settles onto the stem and the
key turns to face you, then the name comes out from behind it - the timing
of anydeck's web intro, centred instead of travelling into a corner. A
loading wheel turns below until the PC's first picture, which then appears
whole. Without a computer, or when nothing comes within 8 seconds (anydeck
is not running), the own screen follows. Inputs and USB keep running while
it plays.

The pictures are rendered from the anydeck frontend's own artwork by
`tools/boot-art` (headless Chrome) and kept in flash, about 100 KB. The word
is set in Ubuntu Bold, the face anydeck's app ships (Ubuntu Font Licence).

## Sleep

| | when | what happens | what wakes it |
|---|---|---|---|
| display asleep | the own screen has been shown `sleepAfterMs` without input | light and panel off, the picture kept | a key, a turn, the PC drawing |
| computer asleep | the computer suspends USB - it sleeps | light and panel off, processor at 80 MHz, inputs looked at every 10 ms | the computer waking; a key or a turn wakes the computer, with `canWakeComputer` |

- While the PC draws, the PC decides: brightness 0 turns light and panel off,
  anything above wakes them. A key does not light a display the PC turned off.
- With `Identity::canWakeComputer = true` the device declares remote wakeup.
  The computer decides when it goes to sleep whether to allow it.
- What was turned to wake the computer does not reach it as a turn.
- Deep sleep is not used: it switches USB off, the computer sees the device
  unplugged, and nothing over USB can wake it again.

## Setting up a project

The library runs on the **ESP32-S3** (and should on the S2: both have USB of
their own) with the Arduino framework, **Arduino core 3.x**. On PlatformIO
that means pioarduino's platform: PlatformIO's own stops at core 2.0.17,
whose USB driver drops the device off the bus when reports go out while
display packets come in.

A `platformio.ini` for an ESP32-S3 Super Mini with an ST7789 panel:

```ini
[env:mydevice]
platform = https://github.com/pioarduino/platform-espressif32/releases/download/55.03.312-1/platform-espressif32.zip
board = esp32-s3-devkitc-1
framework = arduino

; TinyUSB instead of the fixed USB-serial bridge: a vendor-defined HID
; interface needs it. The board definition sets USB_MODE=1; restated with 0.
board_build.extra_flags =
	-DARDUINO_ESP32S3_DEV
	-DARDUINO_USB_MODE=0
	-DARDUINO_RUNNING_CORE=1
	-DARDUINO_EVENT_RUNNING_CORE=1

build_flags =
	; a serial port next to the HID interface, for the log
	-D ARDUINO_USB_CDC_ON_BOOT=1
	-D BOARD_HAS_PSRAM
	; core 3's USB library includes FS.h, and PlatformIO does not hand it the path
	-I ${platformio.packages_dir}/framework-arduinoespressif32/libraries/FS/src
	; --- TFT_eSPI: only with a display ---
	-D USER_SETUP_LOADED=1
	-D USE_HSPI_PORT=1          ; required on the ESP32-S3, or tft.init() crashes
	-D ST7789_DRIVER=1
	-D TFT_WIDTH=240            ; the panel unrotated
	-D TFT_HEIGHT=280
	-D TFT_MOSI=44
	-D TFT_SCLK=43
	-D TFT_CS=3
	-D TFT_DC=2
	-D TFT_RST=1
	-D LOAD_GLCD=1
	-D LOAD_FONT2=1
	-D LOAD_FONT4=1
	-D LOAD_FONT6=1
	-D LOAD_FONT7=1
	-D LOAD_GFXFF=1
	-D SMOOTH_FONT=1
	-D SPI_FREQUENCY=40000000
	-D DISABLE_ALL_LIBRARY_WARNINGS=1

lib_deps =
	https://github.com/crljnlabs/anydeck-library.git

monitor_dtr = 1   ; TinyUSB's serial port sends nothing until DTR is set
```

Board flags such as flash size and PSRAM type depend on the module; the
`keyboard` repository's `platformio.ini` explains each one for the Super Mini.
Do not define `TFT_BL`: the library dims the backlight itself.

Without a display, leave out the TFT_eSPI block. TFT_eSPI is still compiled -
the library depends on it - and warns that `TOUCH_CS` is not defined, which is
harmless; `-D DISABLE_ALL_LIBRARY_WARNINGS=1` silences it.

Next to a checkout instead of from git: `lib_deps = symlink://../anydeck-library`.

## Examples

- `examples/Keypad`: the crljn keypad - six keys, an encoder, a display.
- `examples/Knobs`: two keys and two encoders, no display.

Build one without a project of your own:

```bash
pio ci examples/Keypad --lib . --project-conf examples/platformio.ini
```

## Notes for developers

- `test/descriptor` checks the generated report descriptor on a PC, no board
  needed; the crljn keypad's has to stay byte for byte what it was, because
  anydeck names elements after their usages. The command is at the top of the
  file.
- `-D ANYDECK_USB_STRESS=1` builds a test that sends a report every 10 ms
  whether anything changed or not. Send display pictures meanwhile: a USB
  stack that cannot take both at once drops the device off the bus.
- The names reach the USB stack in an ESP-IDF init step of the secondary
  stage, after every global constructor and before `app_main` starts USB.
  Setting them from the device's constructor would depend on link order.
- Fast buttons are kept in the flash namespace `anydeck`, key `fast-buttons`.
- The boot screen's pictures: `node tools/boot-art/make-boot-art.mjs
  --word-font ../anydeck/frontend/node_modules/@fontsource/ubuntu/files/ubuntu-latin-700-normal.woff2` writes `src/anydeck/BootArt.cpp` from
  `../anydeck/frontend`; `--preview <dir>` also writes the frames as PNGs the
  way the device puts them together. Needs Node 22+ and Google Chrome.
- State of the work: [docs/handover.md](docs/handover.md).
