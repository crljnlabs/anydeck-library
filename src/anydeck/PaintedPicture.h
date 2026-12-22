// A display that is painted (capability flag bit 1): the PC puts the picture
// together itself and sends what changed as rectangles in the display's own
// pixel format. What an LED matrix gets.
//
// Kept free of Arduino so it compiles on a PC too: test/leds checks it there.
// The part around it (LedMatrix) keeps the USB task and the main loop apart.
//
//   0x0D paint  display (1), x, y, width, height (2 each), length of the data
//               in bytes (4); the data follows in 0x02 packets
//   0x02 data   number from 0 (2), then up to 60 bytes
//   0x06 clear  display (1): the picture goes dark
//
// The data is PackBits on bytes for one bit (a header byte n of 0..127 is
// followed by n + 1 literal bytes, 128..255 by one byte repeated n - 126
// times) and on whole pixels for RGB565. One bit: row by row from the top, 8
// pixels to a byte, the leftmost in the highest bit, every row starting a new
// byte, 1 light. RGB565: 2 bytes a pixel, little endian.
//
// The picture is kept in the same layout. A rectangle goes into it only once
// it came whole; a missing packet or data that runs out drops it, and what
// was there stays. Nothing appears before "show".

#pragma once

#include <stdint.h>

namespace anydeck {
namespace detail {

// Report 0x20's display packets this needs, command byte first.
constexpr uint8_t kPacketData = 0x02;
constexpr uint8_t kPacketShow = 0x03;
constexpr uint8_t kPacketBrightness = 0x04;
constexpr uint8_t kPacketOwnScreen = 0x05;
// "Own screen" for every display and every LED, in place of a display number.
constexpr uint8_t kEveryDisplay = 0xFF;
constexpr uint8_t kPacketClear = 0x06;
constexpr uint8_t kPacketPiece = 0x07;
constexpr uint8_t kPacketKeep = 0x0A;
constexpr uint8_t kPacketPaint = 0x0D;
// The next "show" refreshes an e-paper completely (EPaper).
constexpr uint8_t kPacketRefreshFully = 0x0E;

class PaintedPicture {
 public:
  // Bytes of one picture of this size and pixel format (1 RGB565, 2 one bit).
  static uint32_t frameBytes(uint16_t width, uint16_t height, uint8_t pixelFormat);

  // `pending`, `shown` and `staging` hold frameBytes() each, from the caller;
  // all start dark.
  void begin(uint16_t width, uint16_t height, uint8_t pixelFormat, uint8_t* pending, uint8_t* shown,
             uint8_t* staging);
  bool ready() const { return pending_ != nullptr; }

  // 0x0D, 0x02 or 0x06 for this display, command byte first. Anything else
  // is left alone.
  void receive(const uint8_t* packet, uint16_t length);

  // "show": what was painted since becomes the picture. True if anything was.
  bool show();
  // "own screen": the picture shown goes dark and a rectangle coming in is
  // dropped; what was painted is kept for the next "show".
  void dark();

  const uint8_t* shown() const { return shown_; }
  uint16_t width() const { return width_; }
  uint16_t height() const { return height_; }
  uint8_t pixelFormat() const { return format_; }

  // One pixel of a picture in this layout.
  static bool lit(const uint8_t* frame, uint16_t width, uint16_t x, uint16_t y);
  static uint16_t colour(const uint8_t* frame, uint16_t width, uint16_t x, uint16_t y);

  // Rectangles dropped since the start: a packet missing, the data running out.
  uint32_t dropped() const { return dropped_; }

 private:
  void startPaint(const uint8_t* payload, uint16_t length);
  void data(const uint8_t* payload, uint16_t length);
  void decode(uint8_t byte);
  void put(uint8_t byte);
  void commit();

  uint16_t width_ = 0;
  uint16_t height_ = 0;
  uint8_t format_ = 2;
  uint8_t* pending_ = nullptr;
  uint8_t* shown_ = nullptr;
  uint8_t* staging_ = nullptr;
  bool changed_ = false;

  // --- the rectangle coming in ---------------------------------------------
  bool receiving_ = false;
  uint16_t x_ = 0, y_ = 0, w_ = 0, h_ = 0;
  uint32_t bytesLeft_ = 0;   // of the packed data
  uint32_t written_ = 0;     // unpacked bytes in staging_
  uint32_t wanted_ = 0;      // unpacked bytes the rectangle takes
  uint16_t nextNumber_ = 0;
  // PackBits, so a run may span two packets. A unit is a byte for one bit,
  // a pixel of two for RGB565.
  bool needHeader_ = true;
  uint8_t literalsLeft_ = 0;
  uint8_t repeatCount_ = 0;
  uint8_t unit_[2] = {};
  uint8_t unitFill_ = 0;
  uint32_t dropped_ = 0;
};

}  // namespace detail
}  // namespace anydeck
