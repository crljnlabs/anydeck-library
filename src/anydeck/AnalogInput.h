// UNTESTED. Potentiometers and faders: a wiper on an analog pin.

#pragma once

#include <Arduino.h>

#include <functional>

#include "Layout.h"
#include "Place.h"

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

  // Another pin, before Device::begin() - for a sketch that finds out at
  // the start which pin it is (hardware-tests' slider).
  void setPin(uint8_t pin) { pin_ = pin; }

 protected:
  friend class anydeck::Device;

  uint8_t usage() const { return usage_; }

  void begin() {
    pinMode(pin_, INPUT);
    filtered_ = analogRead(pin_);
    accepted_ = filtered_ <= kEnd ? 0 : (filtered_ >= 4095 - kEnd ? 4095 : filtered_);
    value_ = toValue(accepted_);
  }

  // True when value() changed.
  bool update() {
    const uint32_t now = millis();
    if (now - lastSampleMs_ < kSampleMs) {
      return false;
    }
    lastSampleMs_ = now;
    filtered_ = (filtered_ * 3 + analogRead(pin_)) / 4;
    // Near either end it is the end: the smoothing creeps towards the last
    // few counts and the deadband would hold it short of them - turned all
    // the way, it has to say 0 or 255.
    const uint32_t target = filtered_ <= kEnd ? 0 : (filtered_ >= 4095 - kEnd ? 4095 : filtered_);
    const int32_t moved = static_cast<int32_t>(target) - static_cast<int32_t>(accepted_);
    const bool atEnd = (target == 0 || target == 4095) && target != accepted_;
    if (!atEnd && moved > -kDeadband && moved < kDeadband) {
      return false;
    }
    accepted_ = target;
    const uint8_t value = toValue(target);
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
  // Within this much of an end, the value is the end.
  static constexpr uint32_t kEnd = 48;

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
class Potentiometer : public detail::AnalogInput, public Placeable<Potentiometer> {
 public:
  explicit Potentiometer(uint8_t pin, bool reversed = false) : AnalogInput(pin, detail::kUsageDial, reversed) {}
};

// UNTESTED. A slide potentiometer: anydeck sees a fader, an absolute slider.
class Fader : public detail::AnalogInput, public Placeable<Fader> {
 public:
  explicit Fader(uint8_t pin, bool reversed = false) : AnalogInput(pin, detail::kUsageSlider, reversed) {}
};

}  // namespace anydeck
