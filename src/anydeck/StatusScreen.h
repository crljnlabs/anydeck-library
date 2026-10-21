// The own screen the library ships: what the device is doing right now.

#pragma once

#include <Arduino.h>

#include "OwnScreen.h"

namespace anydeck {

// Shows the first encoder's position and last direction, and which keys are
// held, as a grid of tiles in the order the keys were given to the device:
// row by row, up to four to a row. Six keys are two rows of three.
//
// The encoder's button is a modifier here, not an event of its own: holding
// it highlights the encoder panel, releasing it after a short press zeroes
// the counter.
class StatusScreen : public OwnScreen {
 public:
  StatusScreen(uint8_t keys, uint8_t encoders) : keys_(keys), encoders_(encoders) {}

  void begin(Display& display) override;
  void update() override;

  void onKey(uint8_t index, bool pressed) override;
  void onEncoderTurn(uint8_t index, int8_t direction, int32_t position) override;
  void onEncoderButton(uint8_t index, bool pressed) override;

 private:
  void drawChrome();
  void drawEncoder();
  void drawKeyTiles(bool all);
  int16_t tilesTop() const;

  Display* display_ = nullptr;
  uint8_t keys_;
  uint8_t encoders_;

  int32_t encoderPosition_ = 0;
  int32_t drawnEncoderPosition_ = INT32_MIN;
  int8_t encoderDirection_ = 0;
  int8_t drawnEncoderDirection_ = 0;
  bool encoderHeld_ = false;
  bool drawnEncoderHeld_ = false;
  uint32_t encoderPressedAtMs_ = 0;

  // One bit per key, bit 0 = the first key.
  uint32_t keyMask_ = 0;
  uint32_t drawnKeyMask_ = 0;
};

}  // namespace anydeck
