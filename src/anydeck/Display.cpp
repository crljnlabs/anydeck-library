#include "Display.h"

#include "PowerBudget.h"

namespace anydeck {

namespace {

// LEDC settings for the backlight. 5 kHz is well above the audible range and
// far below what would make a panel's LED driver unhappy. The core picks the
// channel itself and addresses it by pin from then on.
constexpr uint32_t kBacklightFrequency = 5000;
constexpr uint8_t kBacklightResolutionBits = 8;

// Brightness the backlight is parked at while the panel is being brought up.
// It turns the backlight into a three-state progress indicator:
//
//   dark         -> the firmware is not running at all
//   dim glow     -> begin() was reached but the panel setup did not finish
//   full + image -> everything worked
//
// Low enough that the panel's uninitialised content is not distracting, high
// enough to be unmistakably lit in a normally lit room.
constexpr uint8_t kAliveBrightness = 40;

// Without rounded corners a small margin still keeps text off the edge.
constexpr int16_t kSquareInset = 4;

// The MIPI commands every TFT_eSPI driver answers to.
constexpr uint8_t kSleepIn = 0x10;
constexpr uint8_t kSleepOut = 0x11;
// After sleep-out the panel needs 5 ms before the next command, and 120 ms
// before it may be sent to sleep again (ST7789 datasheet, "Sleep Out").
constexpr uint32_t kWakeSettleMs = 5;
constexpr uint32_t kAwakeAtLeastMs = 120;

}  // namespace

void Display::begin() {
  // Backlight before the panel, and before anything that could block: see
  // kAliveBrightness for why this is worth a brief glimpse of the panel's
  // uninitialised content.
  if (dimmable()) {
    ledcAttach(config_.backlightPin, kBacklightFrequency, kBacklightResolutionBits);
    setBrightness(kAliveBrightness);
  }

  tft_.init();
  tft_.setRotation(config_.rotation);
  tft_.fillScreen(TFT_BLACK);
  begun_ = true;
  panelAwake_ = true;
  panelWokeMs_ = millis();
}

uint16_t Display::milliamps() const {
  const uint16_t full = config_.milliamps > 0
                            ? config_.milliamps
                            : detail::displayMilliampsAtFull(static_cast<uint32_t>(TFT_WIDTH) * TFT_HEIGHT);
  return detail::displayMilliamps(full, brightness_, dimmable());
}

void Display::setBrightness(uint8_t brightness) {
  // Light off before the panel sleeps, and the panel awake before the light
  // comes on: neither moment shows a blank panel lit.
  if (brightness > 0) {
    setPanelAwake(true);
  }
  brightness_ = brightness;
  if (dimmable()) {
    ledcWrite(config_.backlightPin, brightness);
  }
  if (brightness == 0) {
    setPanelAwake(false);
  }
}

void Display::setPanelAwake(bool awake) {
  if (!begun_ || awake == panelAwake_) {
    return;
  }
  tft_.startWrite();
  if (awake) {
    tft_.writecommand(kSleepOut);
    tft_.endWrite();
    delay(kWakeSettleMs);
    panelWokeMs_ = millis();
  } else {
    const uint32_t awakeFor = millis() - panelWokeMs_;
    if (awakeFor < kAwakeAtLeastMs) {
      delay(kAwakeAtLeastMs - awakeFor);
    }
    tft_.writecommand(kSleepIn);
    tft_.endWrite();
  }
  panelAwake_ = awake;
}

void Display::fadeBrightness(uint8_t target, uint16_t durationMs) {
  const int16_t start = brightness_;
  const int16_t span = static_cast<int16_t>(target) - start;
  if (span == 0 || durationMs == 0) {
    setBrightness(target);
    return;
  }

  constexpr uint8_t kSteps = 32;
  for (uint8_t step = 1; step <= kSteps; ++step) {
    setBrightness(static_cast<uint8_t>(start + (span * step) / kSteps));
    delay(durationMs / kSteps);
  }
  setBrightness(target);
}

int16_t Display::safeInset() const {
  // The point (inset, inset) lies inside a corner's rounding when
  // inset > r - r / sqrt(2); one pixel more keeps it clear. A radius of 43
  // gives 14, which leaves that corner point 2 px inside the rounding.
  const int16_t r = config_.cornerRadius;
  if (r == 0) {
    return kSquareInset;
  }
  return static_cast<int16_t>(r - (r * 7071) / 10000 + 1);
}

}  // namespace anydeck
