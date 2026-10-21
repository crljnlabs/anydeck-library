#include "RotaryEncoder.h"

namespace anydeck {

namespace {

// Half-step quadrature transition table (Ben Buxton, "Rotary encoder, state
// machine implementation", the half-step variant). Row = current state, column
// = the new pin levels as (B << 1) | A. A cell holds the follow-up state, with
// kDirCw / kDirCcw set in the upper bits when a detent was completed.
//
// Half-step because the common encoders click twice per quadrature cycle:
// they rest with both lines high, and again with both lines low. A full-step
// table only completes at one of the two, so it counted every second click.
// This one completes at both - one step per click.
//
// A step is still only emitted after the lines passed through the level in
// between, so a contact that rattles between two levels keeps falling back to
// the rest it came from.
constexpr uint8_t kRestHigh = 0x0;     // both lines high
constexpr uint8_t kCcwBegin = 0x1;     // out of the high rest, counter-clockwise
constexpr uint8_t kCwBegin = 0x2;      // out of the high rest, clockwise
constexpr uint8_t kRestLow = 0x3;      // both lines low
constexpr uint8_t kCwBeginLow = 0x4;   // out of the low rest, clockwise
constexpr uint8_t kCcwBeginLow = 0x5;  // out of the low rest, counter-clockwise

constexpr uint8_t kDirCw = 0x10;
constexpr uint8_t kDirCcw = 0x20;
constexpr uint8_t kStateMask = 0x0f;
constexpr uint8_t kDirMask = 0x30;

const uint8_t kTransitions[6][4] = {
    // kRestHigh
    {kRestLow, kCwBegin, kCcwBegin, kRestHigh},
    // kCcwBegin
    {static_cast<uint8_t>(kRestLow | kDirCcw), kRestHigh, kCcwBegin, kRestHigh},
    // kCwBegin
    {static_cast<uint8_t>(kRestLow | kDirCw), kCwBegin, kRestHigh, kRestHigh},
    // kRestLow
    {kRestLow, kCcwBeginLow, kCwBeginLow, kRestHigh},
    // kCwBeginLow
    {kRestLow, kRestLow, kCwBeginLow, static_cast<uint8_t>(kRestHigh | kDirCw)},
    // kCcwBeginLow
    {kRestLow, kCcwBeginLow, kRestLow, static_cast<uint8_t>(kRestHigh | kDirCcw)},
};

}  // namespace

void RotaryEncoder::begin() {
  // Breakout modules carry their own pull-ups, but the internal ones keep the
  // lines defined when a bare encoder is wired up.
  pinMode(pinA_, INPUT_PULLUP);
  pinMode(pinB_, INPUT_PULLUP);
  if (hasButton()) {
    button_.begin(static_cast<uint8_t>(pinButton_), debounceMs_);
  }

  // Start at the rest the knob is actually in. Either is a detent, and the
  // table only leaves a rest through the level in between, so starting at the
  // other one would cost the first click.
  state_ = sampleLevels() == 0 ? kRestLow : kRestHigh;

  attachInterruptArg(digitalPinToInterrupt(pinA_), onQuadratureEdge, this, CHANGE);
  attachInterruptArg(digitalPinToInterrupt(pinB_), onQuadratureEdge, this, CHANGE);
}

void IRAM_ATTR RotaryEncoder::onQuadratureEdge(void* arg) { static_cast<RotaryEncoder*>(arg)->decode(); }

uint8_t IRAM_ATTR RotaryEncoder::sampleLevels() const {
  return static_cast<uint8_t>((digitalRead(pinB_) << 1) | digitalRead(pinA_));
}

void IRAM_ATTR RotaryEncoder::decode() {
  const uint8_t levels = sampleLevels();
  const uint8_t next = kTransitions[state_ & kStateMask][levels];
  state_ = next & kStateMask;

  const uint8_t direction = next & kDirMask;
  if (direction == 0) {
    return;
  }

  portENTER_CRITICAL_ISR(&lock_);
  pendingSteps_ += (direction == kDirCw) ? 1 : -1;
  portEXIT_CRITICAL_ISR(&lock_);
}

int32_t RotaryEncoder::takeSteps() {
  // The whole batch at once, so no step decoded meanwhile is lost.
  portENTER_CRITICAL(&lock_);
  const int32_t steps = pendingSteps_;
  pendingSteps_ = 0;
  portEXIT_CRITICAL(&lock_);
  return steps;
}

void RotaryEncoder::step(int8_t direction) {
  position_ += direction;
  if (turnCallback_) {
    turnCallback_(direction, position_);
  }
}

detail::DebouncedInput::Event RotaryEncoder::updateButton() {
  if (!hasButton()) {
    return detail::DebouncedInput::Event::kNone;
  }
  const detail::DebouncedInput::Event event = button_.update();
  if (event != detail::DebouncedInput::Event::kNone && buttonCallback_) {
    buttonCallback_(event == detail::DebouncedInput::Event::kPressed);
  }
  return event;
}

}  // namespace anydeck
