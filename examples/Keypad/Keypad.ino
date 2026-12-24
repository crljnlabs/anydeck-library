// The crljn keypad: six keys, a rotary encoder with a push button and a 1.69"
// ST7789 display (240 x 280) on an ESP32-S3 Super Mini.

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

// The module's pins as printed on it: SCL, SDA, DC, CS, RES, BLK.
anydeck::Display screen({
    .panel = anydeck::Panel::kSt7789,
    .width = 240,                  // as sold, portrait
    .height = 280,
    .pins = {.clock = 43, .data = 44, .dc = 2, .cs = 3, .reset = 1},
    .backlightPin = 4,             // dimmable by the PC
    .rotation = 3,                 // landscape: 280 x 240
    .cornerRadius = 43,            // the glass's rounded corners
    .physicalWidthTenthMm = 326,   // 32.6 mm
    .physicalHeightTenthMm = 279,  // 27.9 mm
    .sleepAfterMs = 5 * 60 * 1000, // dark after 5 minutes on its own screen
});

// The product name is what anydeck calls the device until somebody renames it.
//
// at(column, row) says where a part sits, in quarters of a key from the upper
// left: anydeck shows the keypad built that way from the start. Leave it out
// and anydeck lays the parts out in rows.
Anydeck device({.manufacturer = "crljn.labs", .product = "crljn-board", .canWakeComputer = true},  //
               key1.at(0, 9), key2.at(6, 9), key3.at(12, 9),                                       //
               key4.at(0, 15), key5.at(6, 15), key6.at(12, 15),                                    //
               knob.at(0, 1), screen.at(8, 0));

void setup() { device.begin(); }

void loop() { device.loop(); }
