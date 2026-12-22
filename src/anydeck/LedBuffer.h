// What the PC lights on one LED group: packets 0x10 and 0x11 of report 0x20
// into a buffer, shown on "show".
//
// Kept free of Arduino so it compiles on a PC too: test/leds checks it there.
// The part around it (LedGroup) keeps the USB task and the main loop apart.
//
//   0x10 colours  group (1), first LED (2), how many (1), then that many
//                 colours: red, green, blue (, white) - 3 or 4 bytes each, 1
//                 for a brightness-only strip
//   0x11 fill     group (1), first LED (2), how many (2), one colour
//
// Colours stay in the order anydeck sends them, red first; the driver turns
// them into the order its chip wants. Until the first "show" and after "own
// screen" the group is dark.

#pragma once

#include <stdint.h>

namespace anydeck {
namespace detail {

// Report 0x20's LED packets, command byte first.
constexpr uint8_t kPacketLedColours = 0x10;
constexpr uint8_t kPacketLedFill = 0x11;
constexpr uint8_t kPacketPowerLimit = 0x12;
// How far anydeck dims the LEDs on purpose, one byte 0..255 (PowerBudget).
constexpr uint8_t kPacketLedLevel = 0x13;

// What a WS2812's colour draws at full brightness, per colour, in mA - the
// estimate the device contract names.
constexpr uint32_t kMilliampsPerChannel = 20;

class LedBuffer {
 public:
  // `pending` and `shown` hold count x bytesPerLed bytes each, from the
  // caller; both start dark.
  void begin(uint16_t count, uint8_t bytesPerLed, uint8_t* pending, uint8_t* shown);
  bool ready() const { return pending_ != nullptr; }

  uint16_t count() const { return count_; }
  uint8_t bytesPerLed() const { return bytesPerLed_; }
  uint32_t bytes() const { return static_cast<uint32_t>(count_) * bytesPerLed_; }

  // A 0x10 or 0x11 packet for this group, command byte first. LEDs past the
  // group's end are left out.
  void receive(const uint8_t* packet, uint16_t length);

  // "show": what came since becomes what is lit. True if that changed it.
  bool show();
  // "own screen": dark at once, and what came before it is gone. True if
  // that changed what is lit.
  bool dark();

  const uint8_t* shown() const { return shown_; }

  // What colours draw at full brightness, in mA, estimated: 20 mA per colour
  // at 255, as FastLED estimates it.
  static uint32_t milliamps(const uint8_t* colours, uint32_t bytes);

 private:
  void write(uint16_t first, uint32_t many, const uint8_t* colours, uint16_t available, bool same);

  uint16_t count_ = 0;
  uint8_t bytesPerLed_ = 3;
  uint8_t* pending_ = nullptr;
  uint8_t* shown_ = nullptr;
};

}  // namespace detail
}  // namespace anydeck
