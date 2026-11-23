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

// LovyanGFX's SH110x is set up for the SH1107's 128 x 128; the SH1106 on
// 1.3" modules has 64 rows. Laid out like LovyanGFX's SSD1306, so both turn
// the same way with the same rotation.
struct PanelSh1106 : public lgfx::Panel_SH110x {
 protected:
  const uint8_t* getInitCommands(uint8_t listno) const override {
    static constexpr uint8_t kList[] = {
        0xAE,        // display off
        0xD5, 0x80,  // clock
        0xA8, 0x3F,  // 64 rows
        0xD3, 0x00,  // no row offset
        0x40,        // start line 0
        0xAD, 0x8B,  // its own charge pump on
        0xA0,        // columns left to right
        0xC0,        // rows top to bottom
        0xDA, 0x12,  // COM pins alternating
        0x81, 0x80,  // contrast
        0xD9, 0x22,  // precharge
        0xDB, 0x35,  // VCOM level
        0xA4,        // shows its memory
        0xA6,        // not inverted
        0xAF,        // display on
        0xFF, 0xFF,  // end
    };
    return listno == 0 ? kList : nullptr;
  }
};

// LovyanGFX's SSD1306 drives 64 rows; a 0.91" module has 32, on other COM
// pins.
struct PanelSsd1306Rows32 : public lgfx::Panel_SSD1306 {
  PanelSsd1306Rows32() { _compins = 0x02; }

 protected:
  const uint8_t* getInitCommands(uint8_t listno) const override {
    static constexpr uint8_t kList[] = {
        0xAE,        // display off
        0xD5, 0x80,  // clock
        0xA8, 0x1F,  // 32 rows
        0xD3, 0x00,  // no row offset
        0x40,        // start line 0
        0x20, 0x00,  // horizontal addressing
        0xA0,        // columns left to right
        0xC0,        // rows top to bottom
        0xDB, 0x10,  // VCOM level
        0xA4,        // shows its memory
        0x2E,        // no scrolling
        0x8D, 0x14,  // charge pump on
        0xAF,        // display on
        0x81, 0x00,  // contrast
        0xD9, 0x11,  // precharge
        0xFF, 0xFF,  // end
    };
    return listno == 0 ? kList : nullptr;
  }
};

lgfx::Panel_Device* makePanel(Panel panel, uint16_t height) {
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
    case Panel::kGc9b72:
      return new (std::nothrow) lgfx::Panel_GC9B72;
    case Panel::kSsd1306:
      if (height == 32) {
        return new (std::nothrow) PanelSsd1306Rows32;
      }
      return new (std::nothrow) lgfx::Panel_SSD1306;
    case Panel::kSh1106:
      return new (std::nothrow) PanelSh1106;
    case Panel::kEPaper:
      return nullptr;  // GxEPD2's, see EPaperDriver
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
    case Panel::kGc9b72:
      return {360, 360};
    case Panel::kSsd1306:
      return {128, 64};
    case Panel::kSh1106:
      return {132, 64};  // 128 shown, centred
    case Panel::kEPaper:
      return {0, 0};  // its driver's, set by EPaper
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
  bool own = false;  // an e-paper's: GxEPD2 drives it, nothing shares it
};
#if SOC_SPI_PERIPH_NUM > 2
SpiBus gBuses[] = {{SPI3_HOST}, {SPI2_HOST}};
#else
SpiBus gBuses[] = {{SPI2_HOST}};
#endif

// The bus for these pins: the one they already have, or a free one. Null
// when every bus is taken by other pins.
// The I2C ports OLEDs may use, the same way: port 1 first, so the core's Wire
// on port 0 stays the sketch's - and the INA219's.
struct I2cPort {
  int8_t port;
  int8_t clock = -1;
  int8_t data = -1;
};
I2cPort gPorts[] = {{1}, {0}};

const I2cPort* portFor(int8_t clock, int8_t data) {
  for (I2cPort& port : gPorts) {
    if (port.clock == clock && port.data == data) {
      return &port;
    }
  }
  for (I2cPort& port : gPorts) {
    if (port.clock < 0) {
      port.clock = clock;
      port.data = data;
      return &port;
    }
  }
  return nullptr;
}

// The OLED's address: the one given, or 0x3C or 0x3D, whichever answers. 0
// when none does.
uint8_t findOled(const I2cPort& port, uint8_t given) {
  if (lgfx::i2c::init(port.port, port.data, port.clock).has_error()) {
    return 0;
  }
  const uint8_t candidates[] = {given, 0x3C, 0x3D};
  for (uint8_t address : candidates) {
    // A control byte alone: "commands follow", and none does.
    const uint8_t control = 0x00;
    if (address != 0 && lgfx::i2c::transactionWrite(port.port, address, &control, 1).has_value()) {
      return address;
    }
    if (given != 0) {
      return 0;  // the address given is the only one to try
    }
  }
  return 0;
}

const SpiBus* busFor(int8_t clock, int8_t data) {
  for (SpiBus& bus : gBuses) {
    if (bus.clock == clock && bus.data == data) {
      return bus.own ? nullptr : &bus;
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

// A bus for an e-paper alone: a free one, kept from every other display.
// Null when its pins are a display's already, or no bus is left.
const SpiBus* ownBusFor(int8_t clock, int8_t data) {
  for (SpiBus& bus : gBuses) {
    if (bus.clock == clock && bus.data == data) {
      return nullptr;
    }
  }
  for (SpiBus& bus : gBuses) {
    if (bus.clock < 0) {
      bus.clock = clock;
      bus.data = data;
      bus.own = true;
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
  if (ePaper()) {
    // A bus of its own: GxEPD2 drives it through the core's SPI, which must
    // not share a host with LovyanGFX's.
    const SpiBus* spi = ownBusFor(epaperPins_.clock, epaperPins_.data);
    if (spi == nullptr) {
      return false;
    }
    const uint8_t host = spi->host == SPI2_HOST ? 0 : 1;
    if (!epaper_->begin(epaperPins_, host, config_.rotation)) {
      return false;
    }
    begun_ = true;
    return true;
  }
  // Backlight before the panel, and before anything that could block: see
  // kAliveBrightness for why this is worth a brief glimpse of the panel's
  // uninitialised content.
  if (config_.backlightPin >= 0) {
    ledcAttach(config_.backlightPin, kBacklightFrequency, kBacklightResolutionBits);
    setBrightness(kAliveBrightness);
  }

  panel_ = makePanel(config_.panel, panelHeight_);
  if (panel_ == nullptr) {
    return false;
  }
  // An OLED without DC talks I2C; everything else SPI.
  if (oneBit() && config_.pins.dc < 0) {
    const I2cPort* port = portFor(config_.pins.clock, config_.pins.data);
    const uint8_t address = port != nullptr ? findOled(*port, config_.i2cAddress) : 0;
    if (address == 0) {
      return false;
    }
    auto bus = i2c_.config();
    bus.i2c_port = port->port;
    bus.i2c_addr = address;
    bus.pin_scl = config_.pins.clock;
    bus.pin_sda = config_.pins.data;
    bus.freq_write = 400000;
    i2c_.config(bus);
    panel_->setBus(&i2c_);
  } else {
    const SpiBus* spi = busFor(config_.pins.clock, config_.pins.data);
    if (spi == nullptr) {
      return false;
    }
    auto bus = spi_.config();
    bus.spi_host = spi->host;
    // A module without CS only listens in mode 3.
    bus.spi_mode = config_.pins.cs < 0 ? 3 : 0;
    bus.freq_write = config_.spiHz;
    bus.pin_sclk = config_.pins.clock;
    bus.pin_mosi = config_.pins.data;
    bus.pin_miso = -1;
    bus.pin_dc = config_.pins.dc;
    spi_.config(bus);
    panel_->setBus(&spi_);
  }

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
  if (config_.backlightPin < 0 && dimmable()) {
    gfx_.setBrightness(brightness_);  // an OLED: its contrast, dark until it fades in
  }
  return true;
}

uint16_t Display::milliamps() const {
  if (ePaper()) {
    // A few mA while it refreshes, nothing after: no light.
    return config_.milliamps > 0 ? config_.milliamps : 5;
  }
  const uint16_t full = config_.milliamps > 0
                            ? config_.milliamps
                            : detail::displayMilliampsAtFull(static_cast<uint32_t>(panelWidth_) * panelHeight_);
  return detail::displayMilliamps(full, brightness_, dimmable());
}

void Display::setBrightness(uint8_t brightness) {
  if (ePaper()) {
    brightness_ = brightness;  // no light to dim; the picture stays
    return;
  }
  // Light off before the panel sleeps, and the panel awake before the light
  // comes on: neither moment shows a blank panel lit.
  if (brightness > 0) {
    setPanelAwake(true);
  }
  brightness_ = brightness;
  if (config_.backlightPin >= 0) {
    ledcWrite(config_.backlightPin, brightness);
  } else if (oneBit() && begun_) {
    gfx_.setBrightness(brightness);  // an OLED dims itself
  }
  if (brightness == 0) {
    setPanelAwake(false);
  }
}

void Display::setPanelAwake(bool awake) {
  if (!begun_ || ePaper() || awake == panelAwake_) {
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
