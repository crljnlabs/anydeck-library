#include "PowerBudget.h"

namespace anydeck {
namespace detail {

namespace {

// How a measured level moves: down an eighth while over, up this much per
// measurement while well within.
constexpr uint8_t kRecoverStep = 8;
// "Well within": the current under 90 % of the limit, the voltage this far
// above the low mark. Between both marks the level stays where it is.
constexpr uint16_t kVoltageMarginMv = 150;

uint8_t lower(uint8_t level) {
  const uint8_t drop = level / 8 > 0 ? level / 8 : 1;
  return level > drop ? static_cast<uint8_t>(level - drop) : 0;
}

uint8_t raise(uint8_t level) { return level > 255 - kRecoverStep ? 255 : static_cast<uint8_t>(level + kRecoverStep); }

void put16(uint8_t* at, uint32_t value) {
  const uint16_t clipped = static_cast<uint16_t>(value > 0xFFFF ? 0xFFFF : value);
  at[0] = static_cast<uint8_t>(clipped & 0xFF);
  at[1] = static_cast<uint8_t>(clipped >> 8);
}

}  // namespace

void PowerBudget::begin(uint16_t ownMilliamps) {
  own_ = ownMilliamps;
  limit_ = ownMilliamps;
}

void PowerBudget::setLimit(uint16_t milliamps) { limit_ = milliamps == kOwnLimit ? own_ : milliamps; }

void PowerBudget::measure(int32_t milliamps, uint16_t millivolts, uint16_t lowMillivolts) {
  // Over a limit, the level goes down from where it is now - from the
  // estimate's, too, which may well be lower already.
  const uint8_t now = level();
  measuredMa_ = milliamps;
  millivolts_ = millivolts;
  if (milliamps < 0 || limit_ == 0) {
    currentLevel_ = 255;
  } else if (static_cast<uint32_t>(milliamps) > limit_) {
    currentLevel_ = lower(currentLevel_ < now ? currentLevel_ : now);
  } else if (static_cast<uint32_t>(milliamps) * 10 < static_cast<uint32_t>(limit_) * 9) {
    currentLevel_ = raise(currentLevel_);
  }
  if (millivolts == 0 || lowMillivolts == 0) {
    voltageLevel_ = 255;
  } else if (millivolts < lowMillivolts) {
    voltageLevel_ = lower(voltageLevel_ < now ? voltageLevel_ : now);
  } else if (millivolts > lowMillivolts + kVoltageMarginMv) {
    voltageLevel_ = raise(voltageLevel_);
  }
}

uint8_t PowerBudget::levelFor(uint32_t needed, uint16_t limit) {
  if (limit == 0 || needed <= limit) {
    return 255;
  }
  return static_cast<uint8_t>(static_cast<uint32_t>(limit) * 255 / needed);
}

uint8_t PowerBudget::level() const {
  uint8_t level = levelFor(estimate_, limit_);
  level = voltageLevel_ < level ? voltageLevel_ : level;
  return currentLevel_ < level ? currentLevel_ : level;
}

uint8_t PowerBudget::reasons() const {
  uint8_t reasons = 0;
  if (levelFor(estimate_, limit_) < 255) {
    reasons |= kReasonEstimated;
  }
  if (voltageLevel_ < 255) {
    reasons |= kReasonVoltage;
  }
  if (currentLevel_ < 255) {
    reasons |= kReasonMeasured;
  }
  if (brownout_) {
    reasons |= kReasonBrownout;
  }
  return reasons;
}

uint16_t PowerBudget::needed() const {
  uint32_t needed = estimate_;
  const uint8_t shown = level();
  if (measuredMa_ >= 0 && shown > 0) {
    const uint32_t undimmed = static_cast<uint32_t>(measuredMa_) * 255 / shown;
    needed = undimmed > needed ? undimmed : needed;
  }
  return static_cast<uint16_t>(needed > 0xFFFF ? 0xFFFF : needed);
}

void PowerBudget::write(uint8_t* out) const {
  out[0] = level();
  out[1] = reasons();
  put16(out + 2, needed());
  put16(out + 4, limit_);
  put16(out + 6, own_);
  put16(out + 8, millivolts_);
}

}  // namespace detail
}  // namespace anydeck
