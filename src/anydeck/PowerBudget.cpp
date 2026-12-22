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

uint16_t displayMilliampsAtFull(uint32_t pixels) {
  const uint32_t milliamps = 10 + (pixels + 1999) / 2000;
  return static_cast<uint16_t>(milliamps > 0xFFFF ? 0xFFFF : milliamps);
}

uint16_t displayMilliamps(uint16_t full, uint8_t brightness, bool dimmable) {
  if (brightness == 0) {
    return 0;
  }
  if (!dimmable) {
    return full;
  }
  return static_cast<uint16_t>((static_cast<uint32_t>(full) * brightness + 254) / 255);
}

uint32_t max7219Milliamps(uint32_t lit, uint8_t intensity) {
  const uint32_t share = 2u * (intensity > 15 ? 15 : intensity) + 1;
  return (lit * 40u * share + 255) / 256;  // 40 mA, an eighth, share / 32
}

uint16_t ledShare(uint16_t source, uint32_t rest) {
  return source > rest ? static_cast<uint16_t>(source - rest) : 0;
}

void PowerBudget::begin(uint16_t ownMilliamps) {
  own_ = ownMilliamps;
  limit_ = ownMilliamps;
  ownLimit_ = true;
}

void PowerBudget::setOwn(uint16_t ownMilliamps) {
  own_ = ownMilliamps;
  if (ownLimit_) {
    limit_ = ownMilliamps;
  }
}

void PowerBudget::setLimit(uint16_t milliamps) {
  ownLimit_ = milliamps == kOwnLimit;
  limit_ = ownLimit_ ? own_ : milliamps;
}

void PowerBudget::setEstimate(uint32_t milliamps, uint32_t nowMs) {
  if (!periodBegun_ || nowMs - periodMs_ >= 2 * kPeakMs) {
    lastPeak_ = 0;  // nothing from long ago
    peak_ = 0;
    periodMs_ = nowMs;
    periodBegun_ = true;
  } else if (nowMs - periodMs_ >= kPeakMs) {
    lastPeak_ = peak_;
    peak_ = 0;
    periodMs_ = nowMs;
  }
  peak_ = milliamps > peak_ ? milliamps : peak_;
  estimate_ = peak_ > lastPeak_ ? peak_ : lastPeak_;
}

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
  // The estimate is undimmed; what counts against the limit is what is left
  // after anydeck's own fixed dimming.
  uint8_t level = static_cast<uint8_t>(
      static_cast<uint32_t>(fixed_) * levelFor(estimate_ * fixed_ / 255, limit_) / 255);
  level = voltageLevel_ < level ? voltageLevel_ : level;
  return currentLevel_ < level ? currentLevel_ : level;
}

uint8_t PowerBudget::reasons() const {
  uint8_t reasons = 0;
  if (levelFor(estimate_ * fixed_ / 255, limit_) < 255) {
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
