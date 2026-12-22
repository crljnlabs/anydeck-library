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
// What the source allows the LEDs is what it gives less what the rest of the
// device takes: the board, its displays at their brightness of the moment,
// whatever else is declared. So it changes while a display is dimmed.
//
// The estimate that counts is the highest of the last one to two seconds: an
// effect is dimmed by its brightest moment, evenly all through, not only at
// the top of each breath - and what is said in the report stays put while an
// effect runs.
//
// Input report 0x12, the bytes after its id:
//
//   0      how bright the LEDs really are, 0..255 (255: not dimmed)
//   1      why, bits: 0 estimated too much, 1 the voltage drops, 2 measured
//          too much, 3 the last start was a brownout
//   2..3   what the LEDs would draw undimmed, mA: the highest of the last
//          one to two seconds
//   4..5   the limit in force, mA; 0: none
//   6..7   what the device's own power source allows the LEDs, mA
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

// The estimate's highest counts this long, and up to twice this long.
constexpr uint32_t kPeakMs = 1000;

// What the rest of the device takes, estimated where it is not declared.
//
// A display at full brightness: about 10 mA, plus 1 mA for every 2000 pixels
// for a backlight that grows with the panel (a 240 x 280 panel: 44 mA).
uint16_t displayMilliampsAtFull(uint32_t pixels);
// A display now: `full` at full brightness, its backlight dimmed to
// `brightness` if it can be; 0 off.
uint16_t displayMilliamps(uint16_t full, uint8_t brightness, bool dimmable);
// A MAX7219 module's dots, `lit` of them at intensity 0..15: the usual
// modules give a dot 40 mA for one eighth of the time, times the intensity's
// share of it, (2 * intensity + 1) / 32.
uint32_t max7219Milliamps(uint32_t lit, uint8_t intensity);
// What a source of `source` mA leaves the LEDs when `rest` mA go elsewhere.
uint16_t ledShare(uint16_t source, uint32_t rest);

class PowerBudget {
 public:
  // What the device's own source allows its LEDs, mA; also the limit in force
  // until the PC sends one.
  void begin(uint16_t ownMilliamps);
  // What the own source allows now - less while a display is brighter. A
  // limit of the device's own follows it; one the PC sent stays.
  void setOwn(uint16_t ownMilliamps);

  // Packet 0x12: mA, 0 for none, kOwnLimit for the device's own.
  void setLimit(uint16_t milliamps);
  // Packet 0x13: how far anydeck dims the LEDs on purpose, 0..255 (255: not
  // at all) - fixed for a whole setting, so that its brightest moment fits
  // the limit. What it leaves is what the estimate counts; the device's own
  // dimming only steps in when that is still too much.
  void setFixed(uint8_t level) { fixed_ = level; }
  uint8_t fixed() const { return fixed_; }
  // The limit in force, mA; 0: none.
  uint16_t limit() const { return limit_; }
  uint16_t own() const { return own_; }

  // What the LEDs would draw undimmed, estimated from what they show, at
  // `nowMs`. The highest of the last kPeakMs to 2 * kPeakMs counts.
  void setEstimate(uint32_t milliamps, uint32_t nowMs);

  // A measurement, every 100 ms or so. `milliamps` < 0: no current measured;
  // `millivolts` 0: no voltage measured. Each one over its limit takes the
  // level down an eighth; each one well within lets it come back slowly.
  void measure(int32_t milliamps, uint16_t millivolts, uint16_t lowMillivolts);

  // How bright the LEDs may be, 0..255: anydeck's fixed level, dimmed
  // further by the estimate's, and the lowest of that, the voltage's and the
  // measured current's.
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
  uint8_t fixed_ = 255;
  bool ownLimit_ = true;  // the limit in force is own_
  uint32_t estimate_ = 0;  // the highest of the two periods
  uint32_t peak_ = 0;      // the highest in this period
  uint32_t lastPeak_ = 0;  // ... and in the one before
  uint32_t periodMs_ = 0;  // when this period began
  bool periodBegun_ = false;
  int32_t measuredMa_ = -1;
  uint16_t millivolts_ = 0;
  uint8_t voltageLevel_ = 255;
  uint8_t currentLevel_ = 255;
  bool brownout_ = false;
};

}  // namespace detail
}  // namespace anydeck
