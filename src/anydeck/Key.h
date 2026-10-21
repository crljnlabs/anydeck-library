// Keys and toggle switches: a contact that shorts its pin to GND.

#pragma once

#include <Arduino.h>

#include <functional>

#include "DebouncedInput.h"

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
class Key : public detail::Contact {
 public:
  explicit Key(uint8_t pin, uint16_t debounceMs = 15) : Contact(pin, debounceMs) {}
};

// UNTESTED. A toggle switch: stays where it was put. Reported with the HID
// flag "no preferred state", which is what tells anydeck it is a switch and
// not a key. On while the contact is closed.
class ToggleSwitch : public detail::Contact {
 public:
  explicit ToggleSwitch(uint8_t pin, uint16_t debounceMs = 15) : Contact(pin, debounceMs) {}
};

}  // namespace anydeck
