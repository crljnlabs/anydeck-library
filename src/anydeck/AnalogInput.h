// UNTESTED. Potentiometers and faders: a wiper on an analog pin.

#pragma once

#include <Arduino.h>

#include <functional>

#include "Layout.h"

namespace anydeck {

class Device;

namespace detail {

// A value of 0 to 255 read from an ADC pin. The raw reading is smoothed and
// only taken when it moved by more than a little, so a wiper resting between
// two values does not flicker between them in every report.
class AnalogInput {
 public:
  using ChangeCallback = std::function<void(uint8_t value)>;

  AnalogInput(uint8_t pin, uint8_t usage, bool reversed) : pin_(pin), usage_(usage), reversed_(reversed) {}

  // 0 at one end, 255 at the other.
  uint8_t value() const { return value_; }

  void onChange(ChangeCallback callback) { callback_ = std::move(callback); }

 protected:
  friend class anydeck::Device;

  uint8_t usage() const { return usage_; }

  void begin() {
    pinMode(pin_, INPUT);
    filtered_ = analogRead(pin_);
    accepted_ = filtered_;
    value_ = toValue(filtered_);
  }

  // True when value() changed.
  bool update() {
    const uint32_t now = millis();
    if (now - lastSampleMs_ < kSampleMs) {
      return false;
    }
    lastSampleMs_ = now;
    filtered_ = (filtered_ * 3 + analogRead(pin_)) / 4;
    const int32_t moved = static_cast<int32_t>(filtered_) - static_cast<int32_t>(accepted_);
    if (moved > -kDeadband && moved < kDeadband) {
      return false;
    }
    accepted_ = filtered_;
    const uint8_t value = toValue(filtered_);
    if (value == value_) {
      return false;
    }
    value_ = value;
    if (callback_) {
      callback_(value_);
    }
    return true;
  }

 private:
  // The ADC reads 12 bits, 0 to 4095.
  uint8_t toValue(uint32_t raw) const {
    const uint8_t value = static_cast<uint8_t>(raw >> 4);
    return reversed_ ? static_cast<uint8_t>(255 - value) : value;
  }

  static constexpr uint32_t kSampleMs = 5;
  // About one and a half steps of the 0..255 value.
  static constexpr int32_t kDeadband = 24;

  uint8_t pin_;
  uint8_t usage_;
  bool reversed_;
  uint32_t filtered_ = 0;
  uint32_t accepted_ = 0;
  uint8_t value_ = 0;
  uint32_t lastSampleMs_ = 0;
  ChangeCallback callback_;
};

}  // namespace detail

// UNTESTED. A rotary potentiometer: anydeck sees an absolute dial.
// `reversed` swaps the two ends.
class Potentiometer : public detail::AnalogInput {
 public:
  explicit Potentiometer(uint8_t pin, bool reversed = false) : AnalogInput(pin, detail::kUsageDial, reversed) {}
};

// UNTESTED. A slide potentiometer: anydeck sees a fader, an absolute slider.
class Fader : public detail::AnalogInput {
 public:
  explicit Fader(uint8_t pin, bool reversed = false) : AnalogInput(pin, detail::kUsageSlider, reversed) {}
};

}  // namespace anydeck
