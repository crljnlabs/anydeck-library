// Lamps: an LED on a GPIO - on and off, dimmable, or RGB on three pins. The
// PC writes each one as an output report of its own (LED page usages in the
// report descriptor), and it lights at once, without "show".

#pragma once

#include <Arduino.h>

#include "Layout.h"
#include "Place.h"

namespace anydeck {

namespace detail {

class LedHub;

// What every lamp shares: the values the PC wrote, handed from the USB task
// to the main loop.
class LampBase : public Placeable<LampBase> {
 public:
  LampBase(const LampBase&) = delete;
  LampBase& operator=(const LampBase&) = delete;

  LampKind kind() const { return kind_; }

 protected:
  explicit LampBase(LampKind kind) : kind_(kind) {}
  virtual ~LampBase() = default;

  virtual void begin() = 0;
  // Red, green, blue - or one value - 0..255.
  virtual void apply(const uint8_t* values) = 0;

 private:
  friend class LedHub;

  // From the USB task: the report without its id.
  void receive(const uint8_t* report, uint16_t length);
  // From the main loop: what the PC wrote since the last call, if anything.
  bool take(uint8_t* values);
  void lightAgain() { apply(values_); }
  void lightOff() {
    const uint8_t off[3] = {};
    apply(off);
  }

  LampKind kind_;
  uint8_t pending_[3] = {};
  uint8_t values_[3] = {};
  bool fresh_ = false;
  portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
};

}  // namespace detail

// A single LED on a GPIO: on and off, or dimmable with PWM. anydeck sees an
// LED (LED page, Generic Indicator), one bit or 0..255.
//
//   anydeck::Lamp power(13);                                    // on and off
//   anydeck::Lamp glow(14, anydeck::Lamp::kDimmable);
//   anydeck::Lamp sink(15, anydeck::Lamp::kDimmable | anydeck::Lamp::kActiveLow);
class Lamp : public detail::LampBase {
 public:
  static constexpr uint8_t kOnOff = 0;
  static constexpr uint8_t kDimmable = 1u << 0;
  // The pin sinks the LED's current: the LED hangs from 3.3 V, low is on.
  static constexpr uint8_t kActiveLow = 1u << 1;

  explicit Lamp(uint8_t pin, uint8_t options = kOnOff);

 protected:
  void begin() override;
  void apply(const uint8_t* values) override;

 private:
  uint8_t pin_;
  bool activeLow_;
};

// An RGB LED on three PWM pins. anydeck sees an RGB LED: red, green and blue
// channels, 0..255 each.
//
//   anydeck::RgbLamp mood(9, 10, 11);                            // red, green, blue
//   anydeck::RgbLamp mood(9, 10, 11, anydeck::RgbLamp::kCommonAnode);
class RgbLamp : public detail::LampBase {
 public:
  // The LED's common leg goes to 3.3 V and the pins pull the colours down.
  static constexpr uint8_t kCommonAnode = 1u << 0;

  RgbLamp(uint8_t red, uint8_t green, uint8_t blue, uint8_t options = 0);

 protected:
  void begin() override;
  void apply(const uint8_t* values) override;

 private:
  uint8_t pins_[3];
  bool commonAnode_;
};

}  // namespace anydeck
