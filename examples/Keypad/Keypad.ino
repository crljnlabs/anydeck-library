// The crljn keypad: six keys, a rotary encoder with a push button and a 1.69"
// ST7789 display (240 x 280) on an ESP32-S3 Super Mini.
//
// The display's driver and SPI pins are TFT_eSPI build flags; examples/
// platformio.ini has the ones for this panel. Everything else is here.

#include <Anydeck.h>

// Every key shorts its pin to GND; the library turns on the pull-ups. The
// order is the order anydeck numbers the keys in.
anydeck::Key key1(7);
anydeck::Key key2(6);
anydeck::Key key3(5);
anydeck::Key key4(10);
anydeck::Key key5(9);
anydeck::Key key6(8);

// A, B, push button. Turns the wrong way? Swap the first two.
anydeck::RotaryEncoder knob(12, 13, 11);

anydeck::Display screen({
    .rotation = 3,                 // landscape: 280 x 240
    .backlightPin = 4,             // dimmable by the PC
    .cornerRadius = 43,            // the glass's rounded corners
    .physicalWidthTenthMm = 326,   // 32.6 mm
    .physicalHeightTenthMm = 279,  // 27.9 mm
    .sleepAfterMs = 5 * 60 * 1000, // dark after 5 minutes on its own screen
});

// The product name is what anydeck calls the device until somebody renames it.
Anydeck device({.manufacturer = "crljn.labs", .product = "crljn-board", .canWakeComputer = true},  //
               key1, key2, key3, key4, key5, key6, knob, screen);

void setup() { device.begin(); }

void loop() { device.loop(); }
