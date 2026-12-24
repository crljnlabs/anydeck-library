// anydeck: build a device that anydeck understands by naming its parts.
//
//   #include <Anydeck.h>
//
//   anydeck::Key key1(7);
//   anydeck::RotaryEncoder knob(12, 13, 11);
//   Anydeck device({.manufacturer = "me", .product = "my-pad"}, key1, knob);
//
//   void setup() { device.begin(); }
//   void loop() { device.loop(); }
//
// LEDs the same way: a ring, a strip, a matrix, a lamp, and where the power
// comes from -
//
//   anydeck::Ws2812 ring({.pin = 4, .count = 12, .shape = anydeck::LedShape::kRing});
//   anydeck::Lamp power(5);
//   Anydeck device({.manufacturer = "me", .product = "my-pad"}, key1, ring, power);
//
// Where a part sits on the device, so anydeck shows it built that way -
//
//   Anydeck device({.manufacturer = "me", .product = "my-pad"}, key1.at(0, 0), knob.at(6, 0));
//
// README.md says what each part does and which build flags a device needs.

#pragma once

#include "anydeck/AnalogInput.h"
#include "anydeck/Device.h"
#include "anydeck/Display.h"
#include "anydeck/EPaper.h"
#include "anydeck/Hub75Matrix.h"
#include "anydeck/Key.h"
#include "anydeck/Lamp.h"
#include "anydeck/LedMatrix.h"
#include "anydeck/Leds.h"
#include "anydeck/OwnScreen.h"
#include "anydeck/Place.h"
#include "anydeck/PowerSource.h"
#include "anydeck/RotaryEncoder.h"

using Anydeck = anydeck::Device;
