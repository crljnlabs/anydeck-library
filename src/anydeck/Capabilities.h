// The capability report, feature report 0x10: what the descriptor cannot say -
// the displays, the LED groups - as a list of entries, answered page by page.
//
// Kept free of Arduino so it compiles on a PC too: test/leds checks the bytes
// there.
//
// Every entry is one type byte, one length byte, then that many payload bytes.
// A reader that does not know a type skips it by its length. Inside an entry
// the mandatory fields come first, then the optional ones in a fixed order;
// the length says how far the device got.

#pragma once

#include <stdint.h>

namespace anydeck {
namespace detail {

constexpr uint8_t kEntryEnd = 0x00;
constexpr uint8_t kEntryDeviceInfo = 0x01;
constexpr uint8_t kEntryDisplay = 0x02;
constexpr uint8_t kEntryMore = 0x04;
constexpr uint8_t kEntryLedGroup = 0x05;
constexpr uint8_t kEntryFirmware = 0x06;
constexpr uint8_t kEntryPlaces = 0x07;  // Places.h

constexpr uint8_t kProtocolVersion = 1;

// A display's pixel format (byte 4).
constexpr uint8_t kPixelFormatRgb565 = 1;
constexpr uint8_t kPixelFormatOneBit = 2;

// A display's capability flags (byte 12). Bit 0: the light can be dimmed.
// Bit 1: is painted (0x0D) - takes finished rectangles in its pixel format.
// Bit 5: puts pieces together. Bit 6: reads QOI565. Bit 7: keeps pictures.
constexpr uint8_t kFlagDimmable = 1u << 0;
constexpr uint8_t kFlagPainted = 1u << 1;
// Byte 16 of a display entry.
constexpr uint8_t kRefreshEPaper = 1u << 0;
constexpr uint8_t kRefreshPartial = 1u << 1;
constexpr uint8_t kFlagPieces = 1u << 5;
constexpr uint8_t kFlagPacks = 1u << 6;
constexpr uint8_t kFlagKeeps = 1u << 7;

// A display's shape (byte 15).
constexpr uint8_t kShapeRectangle = 0;
constexpr uint8_t kShapeLedDots = 2;  // an LED matrix, drawn as round dots

// An LED group's colour (byte 2) and shape (byte 3).
constexpr uint8_t kLedColourRgb = 1;
constexpr uint8_t kLedColourMono = 2;
constexpr uint8_t kLedColourRgbw = 3;
constexpr uint8_t kLedShapeLine = 0;
constexpr uint8_t kLedShapeRing = 1;

// The longest answer: a feature report of 64 bytes with its id goes through
// any USB stack, a longer one does not.
constexpr uint16_t kPageBytes = 63;
// What one entry's payload may hold: a page less its type, its length and the
// "more" after it.
constexpr uint8_t kEntryPayloadBytes = 58;
// Pages the PC reads at most.
constexpr uint8_t kMaxPages = 16;

// RGB565 of a colour given as 8 bits each.
constexpr uint16_t rgb565(uint8_t red, uint8_t green, uint8_t blue) {
  return static_cast<uint16_t>(((red & 0xF8) << 8) | ((green & 0xFC) << 3) | (blue >> 3));
}

// Entry 0x02. `length` says how many of the payload bytes go out: 15 ends
// with the room for kept pictures (what the keypad's display has always
// said), 22 has every field.
struct DisplayEntry {
  uint16_t width = 0;
  uint16_t height = 0;
  uint8_t pixelFormat = kPixelFormatRgb565;
  uint8_t index = 0;
  uint8_t rotation = 0;
  uint8_t cornerRadius = 0;
  uint16_t physicalWidthTenthMm = 0;
  uint16_t physicalHeightTenthMm = 0;
  uint8_t flags = 0;
  uint16_t keepKb = 0;
  uint8_t shape = kShapeRectangle;
  // Bytes 16 to 19, an e-paper's refresh; all 0 for a display that shows a
  // picture at once.
  uint8_t refresh = 0;             // bit 0 e-paper, bit 1 partial refresh
  uint8_t fullTenths = 0;          // a full refresh, tenths of a second
  uint8_t partialTenths = 0;       // a partial one
  uint8_t partialsBeforeFull = 0;  // 0: anydeck's choice
  uint16_t light = 0xFFFF;  // the colour of a light pixel, for pixel format 2
  uint8_t length = 22;
};

// Entry 0x05, every field.
struct LedGroupEntry {
  uint16_t count = 1;
  uint8_t colour = kLedColourRgb;
  uint8_t shape = kLedShapeLine;
  uint8_t index = 0;
  uint16_t startAngle = 270;  // ring: where LED 0 sits; 0° to the right, clockwise
  uint8_t direction = 0;      // 0 clockwise / from the left, 1 the other way
  uint16_t sizeTenthMm = 0;   // ring: the circle's diameter; line: first to last LED
  uint8_t minFrameMs = 0;     // 0: 33 ms
  uint16_t light = 0xFFFF;    // the light of a brightness-only strip, RGB565
};
constexpr uint8_t kLedGroupEntryBytes = 13;

// The payload, without type and length; returns its length.
uint8_t writeDisplayEntry(const DisplayEntry& entry, uint8_t* out);
uint8_t writeLedGroupEntry(const LedGroupEntry& entry, uint8_t* out);

// The whole list, entries back to back, without the end. Answered in pages of
// at most kPageBytes: an entry that does not fit with the "more" after it
// starts the next page - the same split anydeck's virtual device makes.
class CapabilityList {
 public:
  void clear() { length_ = 0; }
  // False when the list is full, or longer than the PC reads: the entry is
  // left out.
  bool add(uint8_t type, const uint8_t* payload, uint8_t length);

  // Page `number` as the device answers it: its entries, then "more" with the
  // next page's number, or the end. 0 when there is no such page or `room`
  // is too small for it.
  uint16_t page(uint8_t number, uint8_t* out, uint16_t room) const;
  uint8_t pages() const;

  // Every page full, which no list quite reaches: a device with every part
  // the library takes, each with its place, needs about 800 bytes.
  static constexpr uint16_t kCapacity = 960;

 private:
  // Where page `number` starts and ends in bytes_; false if there is none.
  bool span(uint8_t number, uint16_t& from, uint16_t& to) const;

  uint8_t bytes_[kCapacity] = {};
  uint16_t length_ = 0;
};

}  // namespace detail
}  // namespace anydeck
