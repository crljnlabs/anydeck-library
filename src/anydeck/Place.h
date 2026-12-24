// Where a part sits on the device: play.at(0, 0).
//
// Kept free of Arduino so it compiles on a PC too: test/places checks the
// bytes there.

#pragma once

#include <stdint.h>

namespace anydeck {

// What a place says besides where: how large the part is and how it is
// turned. All optional.
struct PlaceOptions {
  // Columns and rows it covers as it sits there, after its turn - an upright
  // fader is 2 wide and 10 high. 0: as many as anydeck's model of it, a
  // display as many as its glass.
  uint8_t width = 0;
  uint8_t height = 0;
  // Quarter turns clockwise, how the part itself is mounted. A fader: 0 has
  // its maximum on the right, 1 at the bottom, 2 on the left, 3 at the top.
  // A display whose picture the firmware already turns (.rotation) stays 0.
  uint8_t turns = 0;
};

namespace detail {

struct Place {
  bool given = false;
  uint8_t column = 0;
  uint8_t row = 0;
  uint8_t width = 0;
  uint8_t height = 0;
  uint8_t turns = 0;

  bool sized() const { return width != 0 || height != 0; }
};

}  // namespace detail

// What every part has: its place on the device, in cells of a quarter key
// (4.75 mm). `column` and `row` are the upper left corner of what it covers,
// seen from above. Say it where the device is put together:
//
//   Anydeck device({.manufacturer = "me", .product = "my-pad"},
//                  play.at(0, 0), next.at(4, 0), volume.at(10, 0));
//
// Not later: the PC asks before setup() runs. A part without a place is laid
// out by anydeck, as all of them are on a device that says nothing.
template <typename Part>
class Placeable {
 public:
  Part& at(uint8_t column, uint8_t row, const PlaceOptions& options = {}) {
    place_.given = true;
    place_.column = column;
    place_.row = row;
    place_.width = options.width;
    place_.height = options.height;
    place_.turns = options.turns % 4;
    return static_cast<Part&>(*this);
  }

  const detail::Place& place() const { return place_; }

 private:
  detail::Place place_;
};

}  // namespace anydeck
