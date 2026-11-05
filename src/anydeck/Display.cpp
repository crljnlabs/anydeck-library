#include "Display.h"

#include <new>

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

// After sleep-out the panel needs 5 ms before the next command, and 120 ms
// before it may be sent to sleep again (ST7789 datasheet, "Sleep Out"; the
// others ask the same or less).
constexpr uint32_t kWakeSettleMs = 5;
constexpr uint32_t kAwakeAtLeastMs = 120;

lgfx::Panel_Device* makePanel(Panel panel) {
  switch (panel) {
    case Panel::kSt7789:
      return new (std::nothrow) lgfx::Panel_ST7789;
    case Panel::kSt7735:
      return new (std::nothrow) lgfx::Panel_ST7735S;
    case Panel::kIli9341:
      return new (std::nothrow) lgfx::Panel_ILI9341;
    case Panel::kSt7796:
      return new (std::nothrow) lgfx::Panel_ST7796;
    case Panel::kIli9488:
      return new (std::nothrow) lgfx::Panel_ILI9488;
    case Panel::kGc9a01:
      return new (std::nothrow) lgfx::Panel_GC9A01;
  }
  return nullptr;
}

// The controller's memory, where a panel smaller than it sits centred.
struct Memory {
  uint16_t width, height;
};

Memory memoryOf(Panel panel) {
  switch (panel) {
    case Panel::kSt7789:
      return {240, 320};
    case Panel::kSt7735:
      return {132, 162};
    case Panel::kIli9341:
      return {240, 320};
    case Panel::kSt7796:
    case Panel::kIli9488:
      return {320, 480};
    case Panel::kGc9a01:
      return {240, 240};
  }
  return {240, 320};
}

// IPS panels show the negative unless told to invert: every ST7789 and GC9A01
// module seen so far is one.
bool invertedByDefault(Panel panel) { return panel == Panel::kSt7789 || panel == Panel::kGc9a01; }

// The SPI buses displays may use, and the clock and data pins each was given
// to. Displays on the same two pins share a bus; SPI3 first, so the core's
// SPI object on SPI2 stays the sketch's.
struct SpiBus {
  spi_host_device_t host;
  int8_t clock = -1;
  int8_t data = -1;
};
#if SOC_SPI_PERIPH_NUM > 2
SpiBus gBuses[] = {{SPI3_HOST}, {SPI2_HOST}};
#else
SpiBus gBuses[] = {{SPI2_HOST}};
#endif

// The bus for these pins: the one they already have, or a free one. Null
// when every bus is taken by other pins.
const SpiBus* busFor(int8_t clock, int8_t data) {
  for (SpiBus& bus : gBuses) {
    if (bus.clock == clock && bus.data == data) {
      return &bus;
    }
  }
  for (SpiBus& bus : gBuses) {
    if (bus.clock < 0) {
      bus.clock = clock;
      bus.data = data;
      return &bus;
    }
  }
  return nullptr;
}

}  // namespace

Display::Display(const DisplayConfig& config) : config_(config) {
  const Memory memory = memoryOf(config.panel);
  panelWidth_ = config.width > 0 ? config.width : memory.width;
  panelHeight_ = config.height > 0 ? config.height : memory.height;
}

bool Display::begin() {
  // Backlight before the panel, and before anything that could block: see
  // kAliveBrightness for why this is worth a brief glimpse of the panel's
  // uninitialised content.
  if (dimmable()) {
    ledcAttach(config_.backlightPin, kBacklightFrequency, kBacklightResolutionBits);
    setBrightness(kAliveBrightness);
  }

  const SpiBus* spi = busFor(config_.pins.clock, config_.pins.data);
  panel_ = makePanel(config_.panel);
  if (spi == nullptr || panel_ == nullptr) {
    return false;
  }

  auto bus = bus_.config();
  bus.spi_host = spi->host;
  // A module without CS only listens in mode 3.
  bus.spi_mode = config_.pins.cs < 0 ? 3 : 0;
  bus.freq_write = config_.spiHz;
  bus.pin_sclk = config_.pins.clock;
  bus.pin_mosi = config_.pins.data;
  bus.pin_miso = -1;
  bus.pin_dc = config_.pins.dc;
  bus_.config(bus);
  panel_->setBus(&bus_);

  const Memory memory = memoryOf(config_.panel);
  auto panel = panel_->config();
  panel.pin_cs = config_.pins.cs;
  panel.pin_rst = config_.pins.reset;
  panel.memory_width = memory.width > panelWidth_ ? memory.width : panelWidth_;
  panel.memory_height = memory.height > panelHeight_ ? memory.height : panelHeight_;
  panel.panel_width = panelWidth_;
  panel.panel_height = panelHeight_;
  panel.offset_x = config_.offsetX >= 0 ? config_.offsetX : (panel.memory_width - panelWidth_) / 2;
  panel.offset_y = config_.offsetY >= 0 ? config_.offsetY : (panel.memory_height - panelHeight_) / 2;
  panel.readable = false;  // no MISO: anydeck never reads the panel
  panel.invert = config_.inverted >= 0 ? config_.inverted == 1 : invertedByDefault(config_.panel);
  panel.rgb_order = config_.redBlueSwapped;
  panel_->config(panel);

  gfx_.setPanel(panel_);
  if (!gfx_.init()) {
    return false;
  }
  gfx_.setRotation(config_.rotation);
  gfx_.fillScreen(static_cast<uint16_t>(0));
  begun_ = true;
  panelAwake_ = true;
  panelWokeMs_ = millis();
  return true;
}

uint16_t Display::milliamps() const {
  const uint16_t full = config_.milliamps > 0
                            ? config_.milliamps
                            : detail::displayMilliampsAtFull(static_cast<uint32_t>(panelWidth_) * panelHeight_);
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
  if (awake) {
    panel_->setSleep(false);
    delay(kWakeSettleMs);
    panelWokeMs_ = millis();
  } else {
    const uint32_t awakeFor = millis() - panelWokeMs_;
    if (awakeFor < kAwakeAtLeastMs) {
      delay(kAwakeAtLeastMs - awakeFor);
    }
    panel_->setSleep(true);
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
