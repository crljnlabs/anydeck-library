# anydeck-library

Build a USB device that [anydeck](https://github.com/crljnlabs/anydeck)
understands - a keypad, a knob box, a screen, a ring of LEDs - by naming its
parts. The library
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
- **What the firmware is**, if you say so: the device, the board, the circuit
  board's revision and the version, for updates through anydeck
  ([Updates through anydeck](#updates-through-anydeck)).
- **Input report `0x01`:** keys, encoder clicks and turns, toggle switches and
  analog values, sent when something changes, and answered when the PC asks
  where everything stands.
- **The capability report `0x10`:** what the descriptor cannot say - the
  displays, their size, rotation, corners and whether they dim.
- **Where the parts sit**, if you say so: anydeck shows the device the way it
  is built ([Where the parts sit](#where-the-parts-sit)).
- **Fast buttons, report `0x11`:** the PC picks, button by button, between
  normal debouncing and reporting the first edge at once. The device keeps the
  setting in flash.
- **The displays, report `0x20`:** the PC sends pictures in pieces; the
  library assembles them, lays them over each other with their opacity and
  the share shown, and pushes what changed to the panel on "show". Brightness
  and "own screen" too. Photos come packed as QOI565 (about half the bytes),
  and the library keeps pictures the PC asks it to keep, so a page or a
  profile seen before comes back without its pixels.
- **A boot screen:** anydeck's web intro - the cap settling onto the stem,
  the key turning to face you, the name coming out - then a loading wheel
  until the PC's first picture.
- **The own screen:** until the PC draws, and whenever it hands a display
  back, the device shows anydeck's logo, the loading wheel and that there
  is no connection - or a screen you write.
- **Sleep:** a display goes dark after a while on the own screen, and the
  whole device turns frugal while the computer sleeps - woken by the computer,
  or waking it with a key.
- **LEDs, report 0x20 and output reports:** rings and strips the PC lights
  LED by LED, LED matrices it paints like a display, and single lamps it
  switches or dims. Shown on "show" together with the displays.
- **Power for the LEDs, report 0x12:** the library estimates what the LEDs
  draw, measures it where it can, dims every LED evenly when that is more
  than the power source allows, and tells anydeck.
- **A serial report** once a monitor is open: why the chip started, free
  memory, what the display feed refused, what the LEDs draw.

## Parts

| Part | | Status |
|---|---|---|
| `anydeck::Key(pin)` | a button that comes back up | tested |
| `anydeck::RotaryEncoder(pinA, pinB, pinButton)` | quadrature encoder, push button optional (`RotaryEncoder::kNoButton`) | tested |
| `anydeck::Display(config)` | a colour display on SPI - ST7789, ST7735, ILI9341, ST7796, ILI9488, GC9A01, GC9B72 - or an OLED, SSD1306 or SH1106, on I2C or SPI | tested with an ST7789 |
| `anydeck::ToggleSwitch(pin)` | a switch that stays where it was put | **untested** |
| `anydeck::ToggleSwitch({.pin, .otherPin})` | a switch with three positions (ON-OFF-ON): one side, the middle, the other side | **untested** |
| `anydeck::Potentiometer(pin)` | rotary potentiometer on an ADC pin, absolute dial | **untested** |
| `anydeck::Fader(pin)` | slide potentiometer on an ADC pin, absolute slider | **untested** |
| `anydeck::Ws2812(config)` | ring or strip of WS2812, WS2812B, SK6812 (RGB or RGBW) | **untested** |
| `anydeck::BoardLed()` | the dev board's own RGB LED, a WS2812 on the board's pin | **untested** |
| `anydeck::Max7219Matrix(config)` | MAX7219 8 x 8 modules in a chain, one bit a dot | **untested** |
| `anydeck::Ws2812Matrix(config)` | WS2812 matrix, any colour on every dot | **untested** |
| `anydeck::Hub75Matrix(config)` | HUB75 panel, with ESP32-HUB75-MatrixPanel-DMA in the build | **untested**, builds against 3.1.0 |
| `anydeck::Lamp(pin, options)` | an LED on a GPIO, on and off or dimmable | **untested** |
| `anydeck::RgbLamp(r, g, b, options)` | an RGB LED on three PWM pins | **untested** |
| `anydeck::PowerSource(config)` | where the power comes from, and what is measured | **untested** |

Tested means: on the crljn keypad, six keys, one encoder and a 1.69" ST7789
panel, with anydeck on macOS. The untested parts follow the contract on paper
and compile; nobody has plugged one in yet. Where the parts sit is checked
byte for byte against anydeck's reader on a PC, not yet on a device.

Contacts - keys, toggle switches, an encoder's push button - short their pin
to GND; the library turns on the internal pull-up. A switch with three
positions has three pins: the middle one to GND, one side to `pin`, the
other to `otherPin`. anydeck sees one switch that stands at 0, 1 (the middle)
or 2, with the triggers "side 1", "middle" and "side 2":

```cpp
anydeck::ToggleSwitch mode({.pin = 12, .otherPin = 13});
mode.onPosition([](uint8_t position) { /* 0, 1 or 2 */ });
```
 An encoder that turns the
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
toggle switches, then the switches with three positions, each kind in the
order given. Change it and anydeck sees
different elements.

The device has to be a global, and the parts can only go into its
constructor, not into `setup()`: the Arduino core starts USB before `setup()`
runs, and the PC reads what the device is made of the moment it is plugged in.

One device takes up to 32 keys, 4 encoders, 16 toggle switches (with two
and three positions together), 8
potentiometers and faders together, 4 displays, 8 LED groups, 4 LED
matrices, 8 lamps and one power source. More are left out, and the serial log
says so. Displays, LED groups, matrices and lamps are numbered in the order
given, each kind on its own; anydeck names them after that number, so keep the
order.

### Where the parts sit

Say where each part sits, and anydeck shows the device the way it is built as
soon as it is plugged in:

```cpp
Anydeck device({.manufacturer = "me", .product = "my-pad"},
               play.at(0, 0), next.at(4, 0), volume.at(10, 0));
```

`at(column, row)` is the upper left corner of the part, seen from above, in
quarters of a key: 4.75 mm. A key covers 4 x 4, so the next one starts at
column 4 - or later, if yours sit further apart. Where you start counting does
not matter, only how the parts lie to each other.

Every part can have a place, and none has to. The parts without one anydeck
lays out in rows, below the others. Once somebody has moved parts in anydeck,
their arrangement stays, whatever the firmware says; "Anordnung vom Gerät" on
the device's page brings yours back.

A part that is larger or smaller than usual, or turned:

```cpp
space.at(4, 12, {.width = 25, .height = 4})   // a key 6.25 wide
fader.at(20, 0, {.width = 2, .height = 10})   // an upright fader, maximum at the top
fader.at(20, 0, {.turns = 1})                 // upright too, maximum at the bottom
screen.at(8, 0, {.turns = 2})                 // a display upside down, picture and all
```

- **`.width`, `.height`:** columns and rows the part covers as it sits there,
  after its turn. A key becomes the keycap of that width (4, 5, 6, 8, 9 or 25
  columns), a fader or display is drawn that large. A display that says its
  size in millimetres needs none, nor does a ring or strip with its
  `.sizeTenthMm`.
- **`.turns`:** quarter turns clockwise. A fader lies with its maximum on the
  right at 0 and on the left at 2; it stands with it at the bottom at 1 and at
  the top at 3. One that is higher than wide stands with it at the top without
  `.turns`. If the value runs the wrong way on the device itself, that is
  `reversed` on the `Fader`.
- **A display mounted upright or upside down** usually needs no `.turns`: its
  `.rotation` already sets the picture upright, and that is how anydeck shows
  it. `.turns` turns the glass together with its picture.

## What works, and what does not

A list kept up to date with the library: what was tried on a device, what
the library offers, what the libraries under it could do with a few lines,
and what does not fit at all. If your part is not here, look for its chip.

### Displays

| | |
|---|---|
| **Tried on a device** | ST7789 240 x 280 (the crljn keypad). E-paper: WeAct 2.13" (GDEY0213B74, SSD1680) - the module through GxEPD2 (hardware-tests `epaper-213`); with anydeck: `epaper-213-anydeck` |
| **In the library, not tried yet** | ST7789 (other sizes), ST7735, ILI9341, ST7796, ILI9488, GC9A01, GC9B72, SSD1306, SH1106 - `Panel::` below. E-paper: 2.13" DEPG0213BN and GDEH0213B73 (Waveshare V2), 2.9" GDEY029T94, 1.54" GDEY0154D67, 4.2" GDEY042T81 - `EPaperPanel::` below |
| **LovyanGFX drives it, the library does not offer it yet** | on SPI: ILI9163, ILI9225, ILI9342, ILI9486, HX8357, GC9107, GC9307, ST7789P3, SSD1351 and SSD1331 (colour OLEDs), SSD1327 (grey OLED), ST7565 (one-bit LCD), Sharp memory LCD. Each is a few lines in `makePanel()` (`Display.cpp`) |
| **GxEPD2 drives it, the library does not offer it yet** | further black and white e-papers (2.66", 2.7", 3.7", 5.83", 7.5"): a line each in `makeEPaperDriver()` (`EPaperDriver.cpp`). Three-colour e-papers (red or yellow) need anydeck's pixel format 3 as well |
| **Does not fit** | Parallel RGB panels (ST7701S, the 480 x 480 and 4" to 7" ESP32-S3 boards), 8-bit parallel shields made for an Arduino Uno, QSPI AMOLEDs (RM67162, SH8601, CO5300) and MIPI-DSI: the library drives SPI and I2C only. HDMI and LVDS panels |
| **Touch** | not yet - neither resistive (XPT2046, on the red 2.8" ILI9341 boards) nor capacitive (CST816, FT6x36, GT911). LovyanGFX has drivers for all of them |

### Inputs

Keys, rotary encoders, toggle switches with two or three positions,
potentiometers and faders need no driver: a GPIO each, an ADC pin for the
analog ones (on an ESP32-S3 GPIO 1 to 20). Not yet: an analog joystick
(anydeck knows joysticks, the library has no part for one), a key matrix
(keys sharing pins), port expanders on I2C (MCP23017, PCF8574).

### LEDs

| | |
|---|---|
| **In the library** | WS2812, WS2812B, WS2811 (12 V strips, the same signal; `.order` when the colours come out swapped), SK6812 RGB and RGBW, MAX7219 matrices, HUB75 panels, single LEDs and RGB LEDs on GPIOs |
| **Does not fit yet** | LEDs with a clock line (APA102, SK9822, HD107S), WS2801, seven-segment drivers (TM1637, TM1638, HT16K33). A new chip is a class deriving from `LedGroup` |

### Sound

Nothing yet. A speaker on an I2S amplifier (MAX98357A) works from a sketch of
your own next to the library.

## Displays

Up to four, different ones too, each set up in the code like every other
part - the controller on the module, its size as sold, and the pins as
printed on it:

```cpp
anydeck::Display screen({
    .panel = anydeck::Panel::kSt7789,
    .width = 240,                // the panel unrotated, as sold
    .height = 280,
    .pins = {.clock = 43, .data = 44, .dc = 2, .cs = 3, .reset = 1},
    .backlightPin = 4,           // PWM, so the PC can dim it; -1 if it cannot
    .rotation = 3,               // a quarter turn each: 1 and 3 are landscape
    .cornerRadius = 43,          // the glass's rounded corners, in pixels
    .physicalWidthTenthMm = 326, // the visible area after rotation, 0 = unknown
    .physicalHeightTenthMm = 279,
    .brightness = 220,           // faded in to at the start
    .fadeInMs = 400,
});
```

The library drives them through [LovyanGFX](https://github.com/lovyan03/LovyanGFX),
which PlatformIO fetches with it.

| `Panel::` | modules | |
|---|---|---|
| `kSt7789` | 1.3" to 2" IPS: 240 x 240, 240 x 280, 240 x 320, 135 x 240, 170 x 320 | tested, 240 x 280 |
| `kSt7735` | 0.96" to 1.8": 80 x 160, 128 x 128, 128 x 160 | **untested** |
| `kIli9341` | 2.4" to 2.8": 240 x 320 | **untested** |
| `kSt7796` | 3.5" to 4": 320 x 480 | **untested** |
| `kIli9488` | 3.5": 320 x 480 | **untested** |
| `kGc9a01` | round 1.28": 240 x 240 | **untested** |
| `kGc9b72` | round 2.1": 360 x 360 | **untested** |
| `kSsd1306` | OLED 0.91" and 0.96": 128 x 32, 128 x 64 | **untested** |
| `kSh1106` | OLED 1.3": 128 x 64 | **untested** |

A colour module's SCL and SDA are SPI despite their names: `clock` and `data`.
Displays on the same `clock` and `data` share them as one bus, each with its
own `cs`; on other pins a display gets a bus of its own - an ESP32-S3 has two.
`.width` and `.height` left out take the controller's full size.

Two more settings, both optional:

```cpp
    .sleepAfterMs = 5 * 60 * 1000,  // dark after 5 min on the own screen; 0 = never
    .bootScreen = false,            // straight to the own screen
```

Displays are numbered in the order given, from 0; LED matrices come after
them. anydeck draws on each on its own, dims each on its own and can hand
each back on its own.

A colour display needs memory for one frame (width x height x 2 bytes) plus
the pieces the PC sends - PSRAM, which the library uses first. Without it the
PC cannot draw on it, and the serial log says so. Half the PSRAM, at most
1 MB, it offers the PC for keeping pictures, shared out evenly between the
colour displays.

### OLEDs

An OLED's pixels are on or off. anydeck paints it finished pictures in one
bit - it dithers or thresholds grey itself - and dims it; the module has no
backlight pin. With four pins it is on I2C: `clock` is SCL, `data` SDA, and
no `dc`. The library finds its address, 0x3C or 0x3D (`.i2cAddress` names
it). A seven-pin module with DC is on SPI like a colour display.

```cpp
anydeck::Display oled({
    .panel = anydeck::Panel::kSsd1306,
    .width = 128,
    .height = 64,
    .pins = {.clock = 9, .data = 8},  // SCL, SDA
    .lightColour = 0xFFFF,            // the colour it lights in: white; blue 0x041F
});
```

Upside down: `.rotation = 2`. Two OLEDs on the same two pins need different
addresses. The library takes I2C port 1 for them, so `Wire` on port 0 stays
free - for an INA219, say, on pins of its own. An OLED gets no waiting screen
and no boot screen: both are made for a colour display.

### E-paper

Black and white, and the picture stays without power. anydeck paints it in
one bit, as an OLED, and knows it is an e-paper: it sends a picture no
sooner than the last refresh can be over and asks for a full refresh now and
then; in between the library refreshes only what changed (about half a
second, without the flicker). The driver is GxEPD2's, so `EPaper` is a class
of its own:

```cpp
anydeck::EPaper paper({
    .panel = anydeck::EPaperPanel::kGdey0213b74,  // WeAct 2.13", the name on the ribbon
    .pins = {.clock = 43, .data = 44, .cs = 3, .dc = 2, .reset = 1, .busy = 4},
    .rotation = 1,  // landscape, 250 wide
});
```

- **8 pins** (BUSY, RES, D/C, CS, SCL, SDA, GND, VCC - WeAct's modules): as
  above, VCC on 3V3.
- **9 pins** (Waveshare's newer modules, with PWR): `.power` names the pin;
  the library drives it high. Waveshare's BS switch stays on 4-line SPI.
- **No RES pin** (tied to the board's reset): `.reset = -1`.

It needs SPI pins of its own - no other display may share them - and gets
neither a boot screen nor an own screen: while the PC does not draw, the
glass keeps what it showed. A refresh holds up the loop; keys are read again
after it, and the PC's packets keep coming in meanwhile.

The driver comes along by itself, nothing to install. It is under the GPL 3,
which matters once you pass the finished firmware on: [Licenses](#licenses).
The compiler says so too when a sketch makes an `EPaper`.

### When a module differs from its kind

```cpp
    .offsetX = 0, .offsetY = 20,  // the picture shifted, or noise along an edge; -1 centres
    .inverted = 0,                // colours as their negative: 1 or 0, -1 the kind's usual
    .redBlueSwapped = true,       // red shows as blue
    .spiHz = 27000000,            // a long cable: slower than 40 MHz
```

### Your own screen

The first colour display shows the library's waiting screen - the logo as the
boot screen leaves it, the wheel still turning, and below it "Es konnte keine
Verbindung aufgebaut werden" - or "Anydeck verbunden" once anydeck has the
device open but draws nothing on it, as for a device without a screen set up
yet. The device cannot tell when anydeck quits, so that stays until the
computer lets go of the bus. The others stay dark. To show something else,
derive from `anydeck::OwnScreen` and draw through LovyanGFX:

```cpp
class Logo : public anydeck::OwnScreen {
 public:
  void begin(anydeck::Display& display) override {
    auto& gfx = display.gfx();
    gfx.fillScreen(static_cast<uint16_t>(0));
    gfx.drawString("hello", display.safeLeft(), display.safeTop(), &lgfx::fonts::Font4);
  }
};
Logo logo;

void setup() {
  device.setOwnScreen(screen, &logo);  // nullptr: dark
  device.begin();
}
```

One screen object per display. `update()` is called on every loop pass while
it is shown, and `onKey`, `onEncoderTurn` and `onEncoderButton` whenever
something happens. Colours are RGB565 as `uint16_t`: LovyanGFX takes a
`uint32_t` as RGB888.

### The boot screen

Plays at the start, on the first colour display that does not turn it off: the logo fades in, the cap settles onto the stem and the
key turns to face you, then the name comes out from behind it - the timing
of anydeck's web intro, centred instead of travelling into a corner. A
loading wheel turns below until the PC's first picture, which then appears
whole - on every display at once. Without a computer, or when nothing comes within 8 seconds (anydeck
is not running), the own screen follows. Inputs and USB keep running while
it plays.

The pictures are rendered from the anydeck frontend's own artwork by
`tools/boot-art` (headless Chrome) and kept in flash, about 100 KB. The word
is set in Ubuntu Bold, the face anydeck's app ships (Ubuntu Font Licence).

## LEDs

Three kinds, each declared like any other part and handed to the device:

| | over the cable | lit by |
|---|---|---|
| **LED group** - a ring or a strip | capability entry `0x05` | packets `0x10` colours and `0x11` fill, shown on "show" |
| **LED matrix** | a display (entry `0x02`) of shape "LED dots", painted | packet `0x0D` paint, shown on "show"; `0x04` brightness |
| **Lamp** - one LED on a GPIO | LED page usages in the report descriptor, an output report each | the PC writes the report; it lights at once |

Until anydeck's first "show", and after it hands the device back ("own
screen"), groups and matrices are dark. While the computer sleeps, every LED
is off. Colours arrive as anydeck means them, gamma included; the library
only puts them into the order the chip wants.

### Rings and strips

```cpp
anydeck::Ws2812 ring({
    .pin = 4,
    .count = 12,
    .shape = anydeck::LedShape::kRing,
    .startAngle = 270,          // where LED 0 sits: 0 right, 90 bottom, 270 top
    .reversed = false,          // true: anticlockwise (a line: from the right)
    .sizeTenthMm = 330,         // ring: the circle's diameter; line: first to last LED
});
anydeck::Ws2812 strip({.pin = 5, .count = 30, .sizeTenthMm = 4833});
anydeck::Ws2812 rgbw({.pin = 6, .count = 60, .white = true});  // SK6812 RGBW
anydeck::BoardLed board;  // the board's own RGB LED: GPIO48 on an ESP32-S3-DevKitC
```

LEDs count from the data pin. Where each one sits anydeck works out from
shape, start and direction. `.order` is the chip's colour order -
`ColourOrder::kGRB` unless said, which is right for WS2812, WS2812B and
SK6812; `.white` makes it RGBW. One LED is a group of one.

The LEDs are driven by the ESP32's RMT in the background, one channel per
group or WS2812 matrix: four on an ESP32-S3. Put 300-500 Ω in the data line
and a capacitor across the LEDs' supply; 3.3 V data reaches a WS2812 over a
short wire, a long one wants a level shifter.

Another chip is another driver: a class deriving from `anydeck::LedGroup`
that writes the colours out in `beginChip()` and `writeChip()` (`Leds.h`).

### Matrices

```cpp
// Four MAX7219 modules: 32 x 8, one bit a dot, 16 steps of brightness.
anydeck::Max7219Matrix matrix({
    .dataPin = 11, .clockPin = 12, .csPin = 10,
    .modules = 4,
    .module = anydeck::Max7219Module::kFc16,  // kParola, kGeneric, kIcStation
    .inputRight = true,   // the first module, at DIN, is on the right
    .rotation = 0,        // quarter turns; 1 and 3 make it 8 x 32
});

// A WS2812 matrix: any colour on every dot.
anydeck::Ws2812Matrix panel({
    .pin = 6, .width = 32, .height = 8,
    .columns = true,      // wired down columns (else along rows)
    .serpentine = true,   // every other one backwards
    .startRight = false, .startBottom = false,  // where LED 0 is
});
```

Width and height come from the declaration: four MAX7219 modules are 32 x 8.
anydeck sees a display in the shape "LED dots", painted - it sends finished
pictures in the display's pixel format - and lights it like a ring, not in
the display tab. A MAX7219 matrix tells anydeck its dots are red; one that
comes out mirrored or upside down wants another `.module` or `.rotation`.
The MAX7219 is driven over three plain GPIOs, so it takes no SPI bus from the
display.

A HUB75 panel needs ESP32-HUB75-MatrixPanel-DMA in `lib_deps` and
`-D NO_GFX=1` in `build_flags` (anydeck draws the pictures itself; without the
flag that library wants Adafruit GFX as well). Without it `Hub75Matrix` does
not exist and everything else builds as before (`Hub75Matrix.h`). Another panel is a class deriving from
`anydeck::LedMatrix` with `beginPanel()` and `drawPanel()`.

### Lamps

```cpp
anydeck::Lamp power(13);                                         // on and off
anydeck::Lamp glow(14, anydeck::Lamp::kDimmable);                // 0..255, PWM
anydeck::Lamp sink(15, anydeck::Lamp::kDimmable | anydeck::Lamp::kActiveLow);
anydeck::RgbLamp mood(16, 17, 18);                               // red, green, blue
anydeck::RgbLamp anode(16, 17, 18, anydeck::RgbLamp::kCommonAnode);
```

anydeck sees an LED (Generic Indicator, one bit or 0..255) or an RGB LED
(red, green and blue channels in an RGB LED collection), each in an output
report of its own, ids 0x02 on.

### Power

A WS2812 draws up to 60 mA at full white; a white ring of 12 is 0.7 A, more
than a USB port gives. So the library estimates what the LEDs draw from the
colours they show (20 mA per colour at full, as FastLED does; about 5 mA a lit
MAX7219 dot), and when that is more than allowed, it dims **all** LEDs
evenly, as little as needed - the groups, the WS2812 and the MAX7219
matrices. A HUB75 panel always has a supply of its own and does not count.
The highest estimate of the last one to two seconds counts: an effect is
dimmed by its brightest moment, evenly all through. It tells anydeck in input
report 0x12: how bright the LEDs really are, why, what they would need, the
limit - at once when the dimming begins or ends, otherwise at most every
500 ms.

The LEDs get what the source gives less what the rest of the device takes,
each estimated unless you declare it:

| What | Estimated as | Declare it with |
|---|---|---|
| the board: processor, USB, regulator | by the chip: ESP32-S3 80 mA, ESP32-S2 60 mA, any other 100 mA | `PowerConfig::boardMilliamps` |
| a display | at full brightness 10 mA plus 1 mA for every 2000 pixels (240 x 280: 44 mA), times its brightness of the moment | `DisplayConfig::milliamps` (at full) |
| anything else on the supply: sensors, a buzzer, a fan | nothing | `PowerConfig::otherMilliamps` |

So the LEDs get more while a display is dimmed or asleep.

```cpp
anydeck::PowerSource power({
    .kind = anydeck::PowerKind::kSupply,
    .milliamps = 4000,         // what the source gives; 0: USB's 500
    .boardMilliamps = 0,       // what the board takes itself; 0: by its chip
    .otherMilliamps = 30,      // anything else on the supply
    .voltagePin = 1,           // a divider from the LEDs' 5 V to an ADC pin
    .dividerTopOhms = 10000,   // supply to pin
    .dividerBottomOhms = 10000,// pin to GND
    .lowMillivolts = 4500,     // below this the LEDs dim
    .ina219Sda = 8, .ina219Scl = 9,  // an INA219 in the LEDs' supply line
});
```

Without a `PowerSource` the device takes USB, 500 mA: on an ESP32-S3 with a
240 x 280 display at full brightness the LEDs may draw 500 - 80 - 44 = 376. The limit starts as the source's every time: anydeck can raise it,
or lift it, for as long as the device runs (packet `0x12`), and the device
remembers nothing. Measuring is optional and makes it safer: with a voltage
divider the LEDs dim while the voltage sinks, before the processor browns
out; with an INA219 (its address is found on its own) they dim while they
draw more than the limit. After a brownout the device says so in report
0x12 until anydeck has heard it, and anydeck puts a raised limit back.

## Sleep

| | when | what happens | what wakes it |
|---|---|---|---|
| display asleep | the display has shown its own screen `sleepAfterMs` without input - each display on its own | light and panel off, the picture kept | a key, a turn, the PC drawing on it |
| computer asleep | the computer suspends USB - it sleeps | light and panel off, processor at 80 MHz, inputs looked at every 10 ms | the computer waking; a key or a turn wakes the computer, with `canWakeComputer` |

- While the PC draws, the PC decides: brightness 0 turns light and panel off,
  anything above wakes them. A key does not light a display the PC turned off.
- With `Identity::canWakeComputer = true` the device declares remote wakeup.
  The computer decides when it goes to sleep whether to allow it.
- What was turned to wake the computer does not reach it as a turn.
- Deep sleep is not used: it switches USB off, the computer sees the device
  unplugged, and nothing over USB can wake it again.

## Setting up a project

The library runs on the **ESP32-S3**, and builds for the **ESP32-S2** (not
tried on one) - the two ESP32s with USB of their own; the C3 and C6 have only
a serial port over USB, the plain ESP32 none - with the Arduino framework, **Arduino core 3.x**. On PlatformIO
that means pioarduino's platform: PlatformIO's own stops at core 2.0.17,
whose USB driver drops the device off the bus when reports go out while
display packets come in.

A `platformio.ini` for an ESP32-S3 Super Mini - displays need nothing in it:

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

lib_deps =
	https://github.com/crljnlabs/anydeck-library.git

monitor_dtr = 1   ; TinyUSB's serial port sends nothing until DTR is set
```

Board flags such as flash size and PSRAM type depend on the module; the
`keyboard` repository's `platformio.ini` explains each one for the Super Mini.

Next to a checkout instead of from git: `lib_deps = symlink://../anydeck-library`.

## Examples

- `examples/Keypad`: the crljn keypad - six keys, an encoder, a display.
- `examples/Knobs`: two keys and two encoders, no display.
- `examples/TwoDisplays`: an ST7789 and a round GC9A01 on one bus, three keys.
- `examples/Oled`: a 0.96" SSD1306 on I2C and three keys.
- `examples/Leds`: a bare ESP32-S3 with a ring, a strip, a MAX7219 matrix and
  an RGB LED.

Build one without a project of your own:

```bash
pio ci examples/Keypad --lib . --project-conf examples/platformio.ini
```

## Updates through anydeck

anydeck installs firmware from the releases of a GitHub repository, or from a
file. Nothing here is required: a firmware that says nothing about itself is
installed just the same, the user then picks the file from the release.

**Say what the firmware is.** anydeck then picks the right file by itself,
shows the installed version and says when there is a newer one:

```cpp
Anydeck device({
    .manufacturer = "me",
    .product = "my-pad",
    //                            device    board           revision version
    .firmware = ANYDECK_FIRMWARE("my-pad", "s3-supermini", "1.0.0", "1.2.0"),
}, play, next, volume);
```

- **device:** what the firmware is for. Keep it the same in every version.
- **board:** the ESP32 board, its chip first: `s3-supermini` (4 MB flash, 2 MB
  PSRAM), `s3-n16r8` (16 MB, 8 MB).
- **revision:** of the circuit board the ESP32 sits on. Raise it when keys or
  displays move to other pins. Start with `1.0.0`, or `0.0.1` for a prototype.
- **version:** of the firmware.

Leave out what you do not want to say with `""`. The four are in the `.bin` as
text, and the device reports them over USB.

**Name the files** in the release, one for each board, always with the
revision:

```
<device>_<board>_rev<revision>.bin

my-pad_s3-supermini_rev1.0.0.bin
my-pad_s3-n16r8_rev1.0.0.bin
```

Lower case letters, digits, dots and hyphens; `_` separates the parts. The
version is the release's tag (`v1.2.0`), not part of the name. Each file is a
full image - bootloader, partition table and program - so it also works on an
empty board. PlatformIO builds it as `firmware.factory.bin`;
`tools/firmware_file.py` gives it its name, and with `--release` makes the
GitHub release:

```bash
pio run
python3 .pio/libdeps/mydevice/anydeck/tools/firmware_file.py --release
```

Files with other names work too. anydeck then looks inside them, and shows a
list when it still cannot tell. A firmware without this library can say the
same four: `docs/device-protocol.md` in the anydeck repository, entry `0x06`.

## Licenses

This library is under the MIT license: use it, change it, sell what you build
with it. A finished firmware also contains the work of others, and their
licenses count as soon as you **pass the firmware on** - as a `.bin` to
download, or on a device you sell or give away. What you build for yourself
asks for nothing.

| In the firmware | License | When |
|---|---|---|
| anydeck-library | MIT | always |
| Arduino core for the ESP32 | LGPL 2.1 or later | always |
| ESP-IDF, TinyUSB (in the core) | Apache 2.0, MIT | always |
| LovyanGFX | MIT and BSD 2-clause | always, nearly all of it only with a `Display` |
| **GxEPD2** | **GPL 3** | only with an `EPaper` |
| Adafruit GFX, Adafruit BusIO | BSD, MIT | only with an `EPaper` |
| ESP32-HUB75-MatrixPanel-DMA | MIT | only with a `Hub75Matrix` |

PlatformIO downloads and compiles GxEPD2 for every sketch, but the linker
leaves it out of a firmware without an `EPaper`: the GPL does not reach that
firmware.

**Without an e-paper**, when you pass the firmware on:

1. Put the license texts of the parts above next to it.
2. Say that it contains the Arduino core, and let whoever gets it swap that
   part for a changed one (LGPL). The simple way: publish your project, with
   the versions you built with. Your own code keeps the license you choose.

**With an e-paper**, all of the above, and the firmware as a whole goes under
the GPL 3:

1. Put your project under the GPL 3, or a license that goes with it, such as
   MIT, and add the GPL 3's text.
2. Publish the source of exactly the version you pass on, with everything it
   takes to build it: your code, `platformio.ini`, the versions of the
   libraries.
3. On a device you sell or give away: say how to put a changed firmware on it.

The compiler reminds you: a sketch that makes an `EPaper` gets a warning that
names GxEPD2 and the GPL 3. It is only a reminder, the build goes on. To turn
it off: `-Wno-attribute-warning` in `build_flags`. The Arduino IDE shows it
only with compiler warnings switched on in its settings.

This is a summary by the people who wrote the library, not legal advice.

## Notes for developers

- `test/descriptor` checks the generated report descriptor on a PC, no board
  needed; the crljn keypad's has to stay byte for byte what it was, because
  anydeck names elements after their usages. The command is at the top of the
  file.
- `test/leds` checks the LEDs' pieces the same way: the capability entries
  and their pages, the LED packets into a group's buffer, painting a matrix,
  the power estimate and the dimming, where a matrix's pixels sit. Its
  expected bytes come from anydeck's virtual device.
- `test/places` checks where the parts sit, as the capability entry says it.
  With `bytes` it prints a device with a part of every kind; anydeck's
  `backend/tests/test_places.py` holds that output and checks that both sides
  name every part the same.
- `test/firmware` checks what a firmware says about itself, as the text in the
  `.bin` and as the capability entry.
- `test/slim` checks that a firmware without a display carries no display
  code: `python3 test/slim/check_slim.py` builds Knobs and Keypad and reads
  their symbols. The device reaches its displays only through `Displays`,
  and only `Device::add(Display&)` makes the object behind it - so the linker
  leaves LovyanGFX's drivers, the feeds and the boot screen out of a sketch
  without a display (about 60 KB). A part only some devices have should
  follow the same pattern.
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
