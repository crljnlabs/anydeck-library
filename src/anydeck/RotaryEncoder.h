// A rotary encoder with an optional push button (KY-040 style: CLK, DT, SW).

#pragma once

#include <Arduino.h>

#include <functional>

#include "DebouncedInput.h"
#include "Place.h"

namespace anydeck {

class Device;

// Decodes the quadrature signal in an interrupt handler and hands completed
// detents to the main loop, so no turn is lost while the loop is busy drawing.
//
// The decoder is a state machine instead of a debounce timer: it only leaves
// a detent through a valid sequence of levels, so contact bounce is rejected
// by construction.
//
// Turns the wrong way? Swap pinA and pinB.
class RotaryEncoder : public Placeable<RotaryEncoder> {
 public:
  // direction is +1 for clockwise and -1 for counter-clockwise; position is
  // the detents counted since the start.
  using TurnCallback = std::function<void(int8_t direction, int32_t position)>;
  using ButtonCallback = std::function<void(bool pressed)>;

  static constexpr int8_t kNoButton = -1;

  // pinA is CLK, pinB is DT, pinButton is SW - or kNoButton for an encoder
  // without one. All three get the internal pull-up.
  RotaryEncoder(uint8_t pinA, uint8_t pinB, int8_t pinButton = kNoButton, uint16_t debounceMs = 15)
      : pinA_(pinA), pinB_(pinB), pinButton_(pinButton), debounceMs_(debounceMs) {}

  int32_t position() const { return position_; }
  bool hasButton() const { return pinButton_ >= 0; }
  bool isButtonPressed() const { return hasButton() && button_.isPressed(); }

  // Called from Device::loop(), once per detent and on every press and
  // release, for anything besides telling the PC.
  void onTurn(TurnCallback callback) { turnCallback_ = std::move(callback); }
  void onButton(ButtonCallback callback) { buttonCallback_ = std::move(callback); }

 private:
  friend class Device;

  void begin();
  // Detents decoded since the last call, signed.
  int32_t takeSteps();
  // One detent in `direction`: moves position() and calls onTurn's callback.
  void step(int8_t direction);
  // A button edge since the last call, if any.
  detail::DebouncedInput::Event updateButton();
  // Whether the push button reports its first edge at once - see
  // DebouncedInput. The turning has no such choice: the state machine needs no
  // waiting.
  void setButtonFast(bool fast) { button_.setFast(fast); }

  // Interrupt entry point, registered for both quadrature pins.
  static void onQuadratureEdge(void* arg);
  // Reads both quadrature pins into the index the transition table expects.
  uint8_t sampleLevels() const;
  // Advances the state machine and, on a completed detent, adds to
  // pendingSteps_. Runs in interrupt context.
  void decode();

  uint8_t pinA_;
  uint8_t pinB_;
  int8_t pinButton_;
  uint16_t debounceMs_;

  detail::DebouncedInput button_;
  TurnCallback turnCallback_;
  ButtonCallback buttonCallback_;

  // Index into the transition table; only touched inside decode().
  volatile uint8_t state_ = 0;
  // Detents decoded but not yet taken, guarded by lock_.
  volatile int32_t pendingSteps_ = 0;
  portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;

  int32_t position_ = 0;
};

}  // namespace anydeck
