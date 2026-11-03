// Where a pixel of an LED matrix's picture sits on its LEDs: turning the
// picture, the wiring of a WS2812 matrix, the modules of a MAX7219 chain.
//
// Kept free of Arduino so it compiles on a PC too: test/leds checks it there.

#pragma once

#include <stdint.h>

namespace anydeck {
namespace detail {

struct Point {
  uint16_t x;
  uint16_t y;
};

// A pixel of the picture the PC paints (width x height after the rotation) on
// the panel as it is built (panelWidth x panelHeight), turned by `rotation`
// quarter turns clockwise. 1 and 3 swap width and height.
inline Point rotate(uint16_t x, uint16_t y, uint8_t rotation, uint16_t panelWidth, uint16_t panelHeight) {
  switch (rotation % 4) {
    case 1:
      return {y, static_cast<uint16_t>(panelHeight - 1 - x)};
    case 2:
      return {static_cast<uint16_t>(panelWidth - 1 - x), static_cast<uint16_t>(panelHeight - 1 - y)};
    case 3:
      return {static_cast<uint16_t>(panelWidth - 1 - y), x};
    default:
      return {x, y};
  }
}

// How the LEDs of a WS2812 matrix are wired: LED 0 at the data pin, in rows
// (or columns) one after the other, every other one backwards when the
// wiring snakes.
struct MatrixWiring {
  uint16_t width = 8;
  uint16_t height = 8;
  bool columns = false;     // the wiring runs down columns rather than along rows
  bool serpentine = true;   // every other row (column) runs the other way
  bool startRight = false;  // LED 0 is on the right
  bool startBottom = false; // LED 0 is at the bottom
};

// The LED a pixel of the panel is, counted from the data pin.
inline uint32_t ledIndex(const MatrixWiring& wiring, uint16_t x, uint16_t y) {
  uint32_t col = wiring.startRight ? wiring.width - 1u - x : x;
  uint32_t row = wiring.startBottom ? wiring.height - 1u - y : y;
  if (!wiring.columns) {
    if (wiring.serpentine && (row % 2) == 1) {
      col = wiring.width - 1u - col;
    }
    return row * wiring.width + col;
  }
  if (wiring.serpentine && (col % 2) == 1) {
    row = wiring.height - 1u - row;
  }
  return col * wiring.height + row;
}

// How the 8 x 8 dots of a MAX7219 module are wired to its digit registers.
// The same three properties MD_MAX72XX names its module types by:
//   digitsAreRows   - a digit register holds a row (else a column)
//   reverseColumns  - the columns run the other way
//   reverseRows     - the rows run the other way
struct Max7219Wiring {
  bool digitsAreRows = true;
  bool reverseColumns = false;
  bool reverseRows = false;
};

struct Max7219Dot {
  uint8_t module;  // 0 is the first at DIN
  uint8_t digit;   // 0..7: register digit + 1
  uint8_t bit;     // 0..7
};

// A dot of a chain of `modules` modules side by side (8 * modules x 8 dots,
// as built), the first module at DIN on the right when `inputRight`.
inline Max7219Dot max7219Dot(const Max7219Wiring& wiring, uint8_t modules, bool inputRight, uint16_t x, uint16_t y) {
  const uint8_t fromLeft = static_cast<uint8_t>(x / 8);
  const uint8_t module = inputRight ? static_cast<uint8_t>(modules - 1 - fromLeft) : fromLeft;
  // Counted the way the chip counts them: the column from the right, as the
  // MAX7219's segment bits run when the module's input is on the right.
  const uint8_t column = static_cast<uint8_t>(wiring.reverseColumns ? x % 8 : 7 - x % 8);
  const uint8_t row = static_cast<uint8_t>(wiring.reverseRows ? 7 - y % 8 : y % 8);
  if (wiring.digitsAreRows) {
    return {module, row, column};
  }
  return {module, column, row};
}

}  // namespace detail
}  // namespace anydeck
