// A small OLED and three keys: an SSD1306, 0.96" and 128 x 64, on I2C. Its
// four pins: VCC to 3.3 V, GND, SCL and SDA to any two free pins.
//
// anydeck paints it finished pictures in one bit - it dithers what is grey -
// and dims it. The library finds its address, 0x3C or 0x3D, itself.

#include <Anydeck.h>

anydeck::Key key1(7);
anydeck::Key key2(6);
anydeck::Key key3(5);

anydeck::Display oled({
    .panel = anydeck::Panel::kSsd1306,
    .width = 128,
    .height = 64,
    .pins = {.clock = 9, .data = 8},  // SCL, SDA
    .physicalWidthTenthMm = 219,      // 21.9 x 10.9 mm
    .physicalHeightTenthMm = 109,
    .lightColour = 0xFFFF,            // white; a blue one: 0x041F
});

Anydeck device({.manufacturer = "me", .product = "oled-pad"}, key1, key2, key3, oled);

void setup() { device.begin(); }

void loop() { device.loop(); }
