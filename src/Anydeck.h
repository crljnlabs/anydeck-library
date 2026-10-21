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
// README.md says what each part does and which build flags a device needs.

#pragma once

#include "anydeck/AnalogInput.h"
#include "anydeck/Device.h"
#include "anydeck/Display.h"
#include "anydeck/Key.h"
#include "anydeck/OwnScreen.h"
#include "anydeck/RotaryEncoder.h"
#include "anydeck/StatusScreen.h"

using Anydeck = anydeck::Device;
