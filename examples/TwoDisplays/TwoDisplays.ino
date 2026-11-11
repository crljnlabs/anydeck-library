// Two different displays on one device: a 1.69" ST7789 (240 x 280) and a
// round 1.28" GC9A01 (240 x 240), with three keys. anydeck draws on each on
// its own.
//
// Both share the clock and data pins - one SPI bus - and each has its own CS,
// DC, reset and backlight. Wired to pins of their own instead, each would get
// a bus of its own; an ESP32-S3 has two.

#include <Anydeck.h>

anydeck::Key key1(7);
anydeck::Key key2(6);
anydeck::Key key3(5);

anydeck::Display left({
    .panel = anydeck::Panel::kSt7789,
    .width = 240,
    .height = 280,
    .pins = {.clock = 12, .data = 11, .dc = 13, .cs = 10, .reset = 14},
    .backlightPin = 15,
    .rotation = 0,
    .cornerRadius = 43,
});

// Round: the corners' rounding is half its width, so anydeck keeps what
// matters inside the circle.
anydeck::Display right({
    .panel = anydeck::Panel::kGc9a01,
    .pins = {.clock = 12, .data = 11, .dc = 17, .cs = 16, .reset = 18},
    .backlightPin = 21,
    .cornerRadius = 120,
});

// The first display shows the library's waiting screen while anydeck does
// not draw on it, the second stays dark.
Anydeck device({.manufacturer = "me", .product = "two-screens"}, key1, key2, key3, left, right);

void setup() { device.begin(); }

void loop() { device.loop(); }
