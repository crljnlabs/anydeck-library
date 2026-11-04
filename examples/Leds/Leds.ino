// LEDs on a bare ESP32-S3, to try without a keypad: a ring of 12 WS2812s, a
// strip of 30, four MAX7219 modules as a 32 x 8 matrix, an RGB LED and one
// key. anydeck lights them from its "Lights up" settings.
//
// Wiring (5 V parts from the board's 5 V pin, every GND together):
//   ring   DIN to GPIO 4, through 330 Ω
//   strip  DIN to GPIO 5, through 330 Ω; 30 LEDs want a supply of their own
//   matrix DIN 11, CLK 12, CS 10 (FC-16 board, input on the right)
//   RGB LED  red 15, green 16, blue 17, each through 220 Ω, common cathode to GND
//   key    GPIO 7 to GND
//
// Power: USB, 500 mA. Of it the LEDs may draw 420 mA - the ESP32-S3 board
// takes about 80 - and when the ring, the strip and the matrix together would
// draw more, all of them are dimmed evenly, as little as needed. anydeck can
// raise the limit.

#include <Anydeck.h>

anydeck::Key key(7);

// Ring: LED 0 at the top, counting clockwise; the LEDs sit on a circle of
// 33 mm.
anydeck::Ws2812 ring({
    .pin = 4,
    .count = 12,
    .shape = anydeck::LedShape::kRing,
    .startAngle = 270,
    .sizeTenthMm = 330,
});

// Strip: 30 LEDs at 60 a metre, 483 mm from the first LED to the last.
anydeck::Ws2812 strip({.pin = 5, .count = 30, .sizeTenthMm = 4833});

// Four 8 x 8 modules in a row: 32 x 8 red dots.
anydeck::Max7219Matrix matrix({.dataPin = 11, .clockPin = 12, .csPin = 10, .modules = 4});

// An RGB LED on three PWM pins.
anydeck::RgbLamp lamp(15, 16, 17);

// USB from a computer; measure nothing. With a supply of its own and a
// voltage divider from its 5 V to GPIO 1:
//   anydeck::PowerSource power({.kind = anydeck::PowerKind::kSupply, .milliamps = 4000,
//                               .voltagePin = 1});
anydeck::PowerSource power({.kind = anydeck::PowerKind::kUsb, .milliamps = 500});

Anydeck device({.manufacturer = "me", .product = "led-box"}, key, ring, strip, matrix, lamp, power);

void setup() { device.begin(); }

void loop() { device.loop(); }
