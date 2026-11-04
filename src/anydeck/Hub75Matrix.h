// A HUB75 panel through ESP32-HUB75-MatrixPanel-DMA - only when that library
// is in the build. Add it to lib_deps, and NO_GFX to the build flags -
// anydeck draws the pictures itself, and without it that library wants
// Adafruit GFX as well:
//
//   lib_deps = mrfaptastic/ESP32 HUB75 LED MATRIX PANEL DMA Display
//   build_flags = -D NO_GFX=1
//
// and, in the Arduino IDE, include its header in the sketch before Anydeck.h:
//
//   #include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
//
// Without it, everything else builds as before and Hub75Matrix does not
// exist.
//
// UNTESTED: builds against version 3.1.0, not tried on a panel.

#pragma once

#if __has_include(<ESP32-HUB75-MatrixPanel-I2S-DMA.h>)

#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

#include "LedMatrix.h"

#define ANYDECK_HAS_HUB75 1

namespace anydeck {

struct Hub75Config {
  // One panel's LEDs across and down, and how many panels are chained.
  uint16_t panelWidth = 64;
  uint16_t panelHeight = 32;
  uint8_t chain = 1;
  // The panel's pins; -1 keeps the library's default for the board.
  int8_t r1 = -1, g1 = -1, b1 = -1, r2 = -1, g2 = -1, b2 = -1;
  int8_t a = -1, b = -1, c = -1, d = -1, e = -1;
  int8_t lat = -1, oe = -1, clk = -1;
  // From one LED to the next, tenths of a millimetre: P4 is 40. 0 unknown.
  uint16_t pitchTenthMm = 0;
  // Until the PC sets one, 0..255.
  uint8_t brightness = 96;
};

// A HUB75 panel (or a chain of them, side by side): RGB565, painted, dimmable.
// It takes a lot of memory and many pins, and is powered on its own: its LEDs
// do not count toward the device's LED power.
class Hub75Matrix : public LedMatrix {
 public:
  explicit Hub75Matrix(const Hub75Config& config);

 protected:
  bool beginPanel() override;
  bool drawPanel(const uint8_t* frame, uint8_t level) override;
  void setPanelBrightness(uint8_t brightness) override;

 private:
  Hub75Config config_;
  MatrixPanel_I2S_DMA* panel_ = nullptr;
};

}  // namespace anydeck

#endif
