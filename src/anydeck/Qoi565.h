// QOI565: QOI (qoiformat.org) on RGB565 pixels, unpacked a byte at a time -
// a run or a pixel may span two packets. The PC packs photos so, which
// PackBits hardly makes smaller (anydeck's display_packets.py, qoi565).
//
// The previous pixel starts black, a table of 64 pixels starts all black;
// r, g, b are the 5, 6, 5 bit parts:
//
//   0b00iiiiii            the table's pixel i
//   0b01rrggbb            the previous with r, g, b changed by -2..1 (+ 2)
//   0b10gggggg rrrrbbbb   g changed by -32..31 (+ 32), r and b by that and
//                         -8..7 more (+ 8)
//   0b11nnnnnn            n 0..61: the previous pixel n + 1 times
//   0xFE lo hi            the pixel itself
//
// Changes wrap round (mod 32, 64, 32). Every pixel but a repeated one goes
// into the table at (r * 3 + g * 5 + b * 7) mod 64.
//
// No Arduino in here: test/qoi565 checks it on a PC.

#pragma once

#include <stdint.h>
#include <string.h>

namespace anydeck {
namespace detail {

class Qoi565 {
 public:
  void reset() {
    memset(table_, 0, sizeof(table_));
    previous_ = 0;
    need_ = 0;
  }

  // One byte in; `emit(pixel, count)` for every pixel it completes.
  template <typename Emit>
  void feed(uint8_t byte, Emit&& emit) {
    if (need_ > 0) {
      held_[2 - need_] = byte;
      if (--need_ > 0) {
        return;
      }
      if (op_ == 0xFE) {
        store(static_cast<uint16_t>(held_[0] | (held_[1] << 8)), emit);
      } else {
        const int dg = (op_ & 0x3F) - 32;
        const uint8_t second = held_[1];  // one byte to come: it lands at the end
        const int r = (red(previous_) + dg + (second >> 4) - 8) & 31;
        const int g = (green(previous_) + dg) & 63;
        const int b = (blue(previous_) + dg + (second & 15) - 8) & 31;
        store(pack(r, g, b), emit);
      }
      return;
    }
    if (byte == 0xFE) {
      op_ = byte;
      need_ = 2;
    } else if (byte >= 0xC0) {
      emit(previous_, static_cast<uint8_t>((byte & 0x3F) + 1));
    } else if (byte >= 0x80) {
      op_ = byte;
      need_ = 1;
    } else if (byte >= 0x40) {
      const int r = (red(previous_) + ((byte >> 4) & 3) - 2) & 31;
      const int g = (green(previous_) + ((byte >> 2) & 3) - 2) & 63;
      const int b = (blue(previous_) + (byte & 3) - 2) & 31;
      store(pack(r, g, b), emit);
    } else {
      store(table_[byte], emit);
    }
  }

 private:
  static int red(uint16_t pixel) { return pixel >> 11; }
  static int green(uint16_t pixel) { return (pixel >> 5) & 0x3F; }
  static int blue(uint16_t pixel) { return pixel & 0x1F; }
  static uint16_t pack(int r, int g, int b) { return static_cast<uint16_t>((r << 11) | (g << 5) | b); }

  template <typename Emit>
  void store(uint16_t pixel, Emit&& emit) {
    table_[(red(pixel) * 3 + green(pixel) * 5 + blue(pixel) * 7) % 64] = pixel;
    previous_ = pixel;
    emit(pixel, 1);
  }

  uint16_t table_[64] = {};
  uint16_t previous_ = 0;
  uint8_t op_ = 0;
  uint8_t need_ = 0;
  uint8_t held_[2] = {};
};

}  // namespace detail
}  // namespace anydeck
