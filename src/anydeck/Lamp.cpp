#include "Lamp.h"

namespace anydeck {

namespace {

// LEDC, as for a display's backlight: well above what an eye sees flicker.
constexpr uint32_t kPwmFrequency = 5000;
constexpr uint8_t kPwmBits = 8;

}  // namespace

// --- what every lamp shares ----------------------------------------------------------

namespace detail {

void LampBase::receive(const uint8_t* report, uint16_t length) {
  if (length == 0) {
    return;
  }
  uint8_t values[3] = {};
  switch (kind_) {
    case LampKind::kOnOff:
      values[0] = (report[0] & 1) ? 255 : 0;
      break;
    case LampKind::kDimmable:
      values[0] = report[0];
      break;
    case LampKind::kRgb:
      for (uint8_t i = 0; i < 3 && i < length; ++i) {
        values[i] = report[i];
      }
      break;
  }
  portENTER_CRITICAL(&lock_);
  memcpy(pending_, values, sizeof(pending_));
  fresh_ = true;
  portEXIT_CRITICAL(&lock_);
}

bool LampBase::take(uint8_t* values) {
  portENTER_CRITICAL(&lock_);
  const bool fresh = fresh_;
  fresh_ = false;
  memcpy(values_, pending_, sizeof(values_));
  portEXIT_CRITICAL(&lock_);
  memcpy(values, values_, sizeof(values_));
  return fresh;
}

}  // namespace detail

// --- Lamp ------------------------------------------------------------------------------

Lamp::Lamp(uint8_t pin, uint8_t options)
    : LampBase((options & kDimmable) ? detail::LampKind::kDimmable : detail::LampKind::kOnOff),
      pin_(pin),
      activeLow_((options & kActiveLow) != 0) {}

void Lamp::begin() {
  if (kind() == detail::LampKind::kDimmable) {
    ledcAttach(pin_, kPwmFrequency, kPwmBits);
  } else {
    pinMode(pin_, OUTPUT);
  }
  const uint8_t off[3] = {};
  apply(off);
}

void Lamp::apply(const uint8_t* values) {
  if (kind() == detail::LampKind::kDimmable) {
    ledcWrite(pin_, activeLow_ ? 255 - values[0] : values[0]);
  } else {
    digitalWrite(pin_, (values[0] != 0) != activeLow_ ? HIGH : LOW);
  }
}

// --- RgbLamp ---------------------------------------------------------------------------

RgbLamp::RgbLamp(uint8_t red, uint8_t green, uint8_t blue, uint8_t options)
    : LampBase(detail::LampKind::kRgb), pins_{red, green, blue}, commonAnode_((options & kCommonAnode) != 0) {}

void RgbLamp::begin() {
  for (uint8_t pin : pins_) {
    ledcAttach(pin, kPwmFrequency, kPwmBits);
  }
  const uint8_t off[3] = {};
  apply(off);
}

void RgbLamp::apply(const uint8_t* values) {
  for (uint8_t i = 0; i < 3; ++i) {
    ledcWrite(pins_[i], commonAnode_ ? 255 - values[i] : values[i]);
  }
}

}  // namespace anydeck
