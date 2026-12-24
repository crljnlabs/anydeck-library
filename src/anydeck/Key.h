// Keys and toggle switches: a contact that shorts its pin to GND.

#pragma once

#include <Arduino.h>

#include <functional>

#include "DebouncedInput.h"
#include "Place.h"

namespace anydeck {

class Device;

namespace detail {

// What a key and a toggle switch share: one debounced contact on one pin,
// active low with the internal pull-up.
class Contact {
 public:
  using ChangeCallback = std::function<void(bool pressed)>;

  explicit Contact(uint8_t pin, uint16_t debounceMs) : pin_(pin), debounceMs_(debounceMs) {}

  // The debounced state: what anydeck is told.
  bool isPressed() const { return input_.isPressed(); }

  // Called from Device::loop() on every press and release, for anything the
  // firmware wants to do besides telling the PC - an LED, a sound.
  void onChange(ChangeCallback callback) { callback_ = std::move(callback); }

  uint8_t pin() const { return pin_; }

 protected:
  friend class anydeck::Device;

  void begin() { input_.begin(pin_, debounceMs_); }
  // An edge since the last call, if any.
  DebouncedInput::Event update() {
    const DebouncedInput::Event event = input_.update();
    if (event != DebouncedInput::Event::kNone && callback_) {
      callback_(event == DebouncedInput::Event::kPressed);
    }
    return event;
  }
  void setFast(bool fast) { input_.setFast(fast); }

  uint8_t pin_;
  uint16_t debounceMs_;
  DebouncedInput input_;
  ChangeCallback callback_;
};

}  // namespace detail

// A key: a button that comes back up when let go. anydeck sees press,
// release, click and hold.
//
// The pin is pulled up internally and the key shorts it to GND.
class Key : public detail::Contact, public Placeable<Key> {
 public:
  explicit Key(uint8_t pin, uint16_t debounceMs = 15) : Contact(pin, debounceMs) {}
};

// A toggle switch with three positions (ON-OFF-ON): `pin` closes on one
// side, `otherPin` on the other, neither in the middle.
struct ToggleSwitchConfig {
  uint8_t pin = 0;
  int8_t otherPin = -1;  // -1: an ordinary switch with two positions
  uint16_t debounceMs = 15;
};

// UNTESTED. A toggle switch: stays where it was put. Reported with the HID
// flag "no preferred state", which is what tells anydeck it is a switch and
// not a key.
//
//   anydeck::ToggleSwitch power(12);                                // on and off
//   anydeck::ToggleSwitch mode({.pin = 12, .otherPin = 13});        // three positions
//
// Two positions: on while the contact is closed. Three positions: the lever's
// middle pin to GND, one side to `pin`, the other to `otherPin`; anydeck
// sees one switch with the positions 0 (`pin` closed), 1 (the middle) and 2
// (`otherPin` closed).
class ToggleSwitch : public detail::Contact, public Placeable<ToggleSwitch> {
 public:
  using PositionCallback = std::function<void(uint8_t position)>;

  explicit ToggleSwitch(uint8_t pin, uint16_t debounceMs = 15) : Contact(pin, debounceMs) {}
  explicit ToggleSwitch(const ToggleSwitchConfig& config)
      : Contact(config.pin, config.debounceMs), otherPin_(config.otherPin) {}

  bool threePositions() const { return otherPin_ >= 0; }

  // Where the lever stands. Two positions: 1 on, 0 off. Three: 0 at `pin`,
  // 1 in the middle, 2 at `otherPin` - and the middle as well should both
  // contacts be closed, which only a wiring fault does.
  uint8_t position() const {
    if (!threePositions()) {
      return isPressed() ? 1 : 0;
    }
    const bool a = input_.isPressed();
    const bool b = other_.isPressed();
    return a == b ? 1 : (a ? 0 : 2);
  }

  // Called from Device::loop() whenever a three-position switch moves; a
  // two-position one calls onChange().
  void onPosition(PositionCallback callback) { positionCallback_ = std::move(callback); }

 protected:
  friend class anydeck::Device;

  void begin() {
    Contact::begin();
    if (threePositions()) {
      other_.begin(static_cast<uint8_t>(otherPin_), debounceMs_);
      last_ = position();
    }
  }
  // A three-position switch: true when it moved since the last call.
  bool updatePosition() {
    input_.update();
    other_.update();
    const uint8_t now = position();
    if (now == last_) {
      return false;
    }
    last_ = now;
    if (positionCallback_) {
      positionCallback_(now);
    }
    return true;
  }
  void setFast(bool fast) {
    Contact::setFast(fast);
    other_.setFast(fast);
  }

 private:
  int8_t otherPin_ = -1;
  detail::DebouncedInput other_;
  uint8_t last_ = 1;
  PositionCallback positionCallback_;
};

}  // namespace anydeck
