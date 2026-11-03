// What the LEDs may draw, and how far they are dimmed for it: input report
// 0x12 and packet 0x12 of report 0x20.
//
// Kept free of Arduino so it compiles on a PC too: test/leds checks it there.
//
// The firmware estimates what the LEDs would draw from the colours they show
// (20 mA per colour at 255) and, where it can, measures the current or the
// voltage. Only when that is more than the limit in force does it dim - all
// LEDs evenly, as little as needed. The limit is what the device's own power
// source allows its LEDs until the PC sends another one; the device remembers
// none, so every start begins with its own.
//
// Input report 0x12, the bytes after its id:
//
//   0      how bright the LEDs really are, 0..255 (255: not dimmed)
//   1      why, bits: 0 estimated too much, 1 the voltage drops, 2 measured
//          too much, 3 the last start was a brownout
//   2..3   what the LEDs would draw undimmed, mA
//   4..5   the limit in force, mA; 0: none
//   6..7   what the device's own power source allows, mA
//   8..9   the voltage in mV when measured, else 0

#pragma once

#include <stdint.h>

namespace anydeck {
namespace detail {

constexpr uint8_t kReasonEstimated = 1u << 0;
constexpr uint8_t kReasonVoltage = 1u << 1;
constexpr uint8_t kReasonMeasured = 1u << 2;
constexpr uint8_t kReasonBrownout = 1u << 3;

// Packet 0x12's value that hands the limit back to the device.
constexpr uint16_t kOwnLimit = 0xFFFF;

class PowerBudget {
 public:
  // What the device's own source allows its LEDs, mA; also the limit in force
  // until the PC sends one.
  void begin(uint16_t ownMilliamps);

  // Packet 0x12: mA, 0 for none, kOwnLimit for the device's own.
  void setLimit(uint16_t milliamps);
  // The limit in force, mA; 0: none.
  uint16_t limit() const { return limit_; }
  uint16_t own() const { return own_; }

  // What the LEDs would draw undimmed, estimated from what they show.
  void setEstimate(uint32_t milliamps) { estimate_ = milliamps; }

  // A measurement, every 100 ms or so. `milliamps` < 0: no current measured;
  // `millivolts` 0: no voltage measured. Each one over its limit takes the
  // level down an eighth; each one well within lets it come back slowly.
  void measure(int32_t milliamps, uint16_t millivolts, uint16_t lowMillivolts);

  // How bright the LEDs may be, 0..255: the lowest of the estimate's, the
  // voltage's and the measured current's.
  uint8_t level() const;
  uint8_t reasons() const;
  // What the LEDs would draw undimmed: the estimate, or the measured current
  // scaled back up where that is more.
  uint16_t needed() const;

  void setBrownout(bool brownout) { brownout_ = brownout; }
  bool brownout() const { return brownout_; }

  // Input report 0x12 without its id, 10 bytes.
  void write(uint8_t* out) const;

  // How bright LEDs that would draw `needed` mA may be under `limit` mA
  // (0: none): 255 when they fit, else just low enough.
  static uint8_t levelFor(uint32_t needed, uint16_t limit);

  // A colour value dimmed to `level`.
  static uint8_t dim(uint8_t value, uint8_t level) {
    return static_cast<uint8_t>((static_cast<uint16_t>(value) * level) / 255);
  }

 private:
  uint16_t own_ = 0;
  uint16_t limit_ = 0;
  uint32_t estimate_ = 0;
  int32_t measuredMa_ = -1;
  uint16_t millivolts_ = 0;
  uint8_t voltageLevel_ = 255;
  uint8_t currentLevel_ = 255;
  bool brownout_ = false;
};

}  // namespace detail
}  // namespace anydeck
