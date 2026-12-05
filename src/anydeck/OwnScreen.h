// What the display shows while the PC does not draw.

#pragma once

#include <Arduino.h>

#include "Display.h"

namespace anydeck {

// The device's own screen: shown from the start until the PC's first picture,
// and again whenever the PC hands the display back. The library ships a
// waiting screen - the logo and whether anydeck is connected; a firmware can draw anything else - a logo, a clock - by
// deriving from this and passing it to Device::setOwnScreen().
//
// The events arrive whether the screen is shown or not, so it is up to date
// when it comes back.
class OwnScreen {
 public:
  virtual ~OwnScreen() = default;

  // Draws the whole screen. Called at the start and each time the PC hands
  // the display back.
  virtual void begin(Display& display) = 0;
  // Called on every pass of the main loop while the screen is shown. Draw
  // only what changed: the loop also reads the inputs.
  virtual void update() {}

  virtual void onKey(uint8_t /*index*/, bool /*pressed*/) {}
  virtual void onEncoderTurn(uint8_t /*index*/, int8_t /*direction*/, int32_t /*position*/) {}
  virtual void onEncoderButton(uint8_t /*index*/, bool /*pressed*/) {}
};

}  // namespace anydeck
