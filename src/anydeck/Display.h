// A display - colour on SPI, or a one-bit OLED on I2C or SPI - through
// LovyanGFX.

#pragma once

#include <Arduino.h>

#include <LovyanGFX.hpp>

#include "EPaperDriver.h"
#include "Feed.h"
#include "Place.h"

namespace anydeck {

class OwnScreen;
namespace detail {
class DisplayHub;
}

// The controller on the display module - printed on the module, or in the
// seller's description. Each keeps its usual settings; DisplayConfig can
// change them where a module differs.
enum class Panel : uint8_t {
  kSt7789,   // 1.3" to 2" IPS: 240 x 240, 240 x 280, 240 x 320, 135 x 240, 170 x 320
  kSt7735,   // 0.96" to 1.8": 80 x 160, 128 x 128, 128 x 160
  kIli9341,  // 2.4" to 2.8": 240 x 320
  kSt7796,   // 3.5" to 4": 320 x 480
  kIli9488,  // 3.5": 320 x 480
  kGc9a01,   // round, 1.28": 240 x 240
  kGc9b72,   // round, 2.1": 360 x 360
  // One-bit OLEDs: every pixel on or off. On I2C (4 pins: VCC GND SCL SDA)
  // or SPI (7 pins, with DC).
  kSsd1306,  // 0.91" and 0.96": 128 x 32, 128 x 64
  kSh1106,   // 1.3": 128 x 64
  // An e-paper: made by EPaper (EPaper.h), never named in a DisplayConfig.
  kEPaper,
};

// The pins the module is wired to, by what the module calls them. With a DC
// pin the display is on SPI, whatever its SCL and SDA are called; an OLED
// without one is on I2C.
struct DisplayPins {
  int8_t clock = -1;  // SCL, SCK or CLK
  int8_t data = -1;   // SDA, MOSI or DIN
  int8_t dc = -1;     // DC or RS; -1 on I2C
  // CS. Displays on the same clock and data pins share them, each with its
  // own CS - or on I2C its own address. -1 when the module has none: on SPI
  // it then needs pins of its own.
  int8_t cs = -1;
  int8_t reset = -1;  // RES or RST; -1 when tied to the board's reset
};

// What the firmware knows about the display. Everything is set here: the
// library needs no build flags for it.
struct DisplayConfig {
  Panel panel = Panel::kSt7789;
  // The panel's pixels unrotated, as the seller gives them - portrait for
  // most. 0 takes the controller's full size.
  uint16_t width = 0;
  uint16_t height = 0;
  DisplayPins pins;

  // The backlight's pin (BLK, BL or LED), driven with PWM so the PC can dim
  // it. -1 when the backlight is wired to power and cannot be dimmed; anydeck
  // then offers no brightness. An OLED has none and dims itself.
  int8_t backlightPin = -1;

  // 0 and 2 portrait, 1 and 3 landscape, each a quarter turn on from the one
  // before. Reported to the PC as the rotation the firmware already applies.
  uint8_t rotation = 0;

  // The rounding of the glass's corners, in pixels: the outermost pixels sit
  // behind it. The PC keeps what matters out of there. A round display's is
  // half its width.
  uint8_t cornerRadius = 0;

  // The visible area in tenths of a millimetre, after the rotation. 0 is
  // unknown.
  uint16_t physicalWidthTenthMm = 0;
  uint16_t physicalHeightTenthMm = 0;

  // An OLED: the colour its pixels light in, RGB565 - white 0xFFFF, blue
  // 0x041F. anydeck shows the display in it.
  uint16_t lightColour = 0xFFFF;

  // What the display draws at full brightness, mA - its backlight above all.
  // 0: estimated from its pixels, about 10 mA plus 1 mA for every 2000 (a
  // 240 x 280 panel: 44 mA). It counts against what the LEDs may draw, at the
  // brightness of the moment.
  uint16_t milliamps = 0;

  // The backlight fades in to this at the start, over fadeInMs.
  uint8_t brightness = 220;
  uint16_t fadeInMs = 400;

  // While the display shows the device's own screen, it goes to sleep after
  // this long without a key, a turn or a picture from the PC; the next one
  // wakes it. 0 keeps it on. While the PC draws, the PC decides.
  uint32_t sleepAfterMs = 0;

  // The boot screen: anydeck's logo turning to face you and the name coming
  // out, then a loading wheel until the PC's first picture. On one colour
  // display only, the first that asks for it.
  bool bootScreen = true;

  // --- only when a module differs from its kind -------------------------------
  // The picture sits shifted, or a stripe of noise shows along an edge: where
  // the panel starts in the controller's memory, unrotated. -1 centres it,
  // which is right for nearly every module.
  int16_t offsetX = -1;
  int16_t offsetY = -1;
  // Colours come out as their negative: 1 or 0 against what the kind usually
  // needs. -1 keeps that.
  int8_t inverted = -1;
  // Red shows as blue and blue as red.
  bool redBlueSwapped = false;
  // The SPI clock. 40 MHz suits the short ribbons of these modules; a long
  // cable may need less.
  uint32_t spiHz = 40000000;
  // An OLED on I2C: its address. 0 finds it - 0x3C, or 0x3D with the
  // module's address pad moved.
  uint8_t i2cAddress = 0;
};

// Owns the panel, its orientation and its backlight, and hands out the
// LovyanGFX device for drawing. What the PC sends is drawn by the library;
// the device's own screen (OwnScreen) draws through gfx().
class Display : public Placeable<Display> {
 public:
  explicit Display(const DisplayConfig& config);

  const DisplayConfig& config() const { return config_; }

  // The panel as the firmware addresses it, after the rotation. Known before
  // begin(): the PC may ask before setup() ran.
  int16_t width() const { return config_.rotation % 2 == 1 ? panelHeight_ : panelWidth_; }
  int16_t height() const { return config_.rotation % 2 == 1 ? panelWidth_ : panelHeight_; }

  // An OLED or an e-paper: every pixel on or off. anydeck paints it finished
  // pictures.
  bool oneBit() const {
    return config_.panel == Panel::kSsd1306 || config_.panel == Panel::kSh1106 || ePaper();
  }
  // An e-paper (EPaper): no light, no LovyanGFX - gfx() draws nothing on it.
  bool ePaper() const { return epaper_ != nullptr; }

  bool dimmable() const { return !ePaper() && (config_.backlightPin >= 0 || oneBit()); }

  // 0 = off, 255 = full brightness. 0 also puts the panel itself to sleep,
  // and anything above 0 wakes it; it keeps its picture meanwhile.
  void setBrightness(uint8_t brightness);
  uint8_t brightness() const { return brightness_; }
  // Ramps the backlight to `target` over `durationMs`, blocking.
  void fadeBrightness(uint8_t target, uint16_t durationMs);

  // For drawing. Colours are RGB565 as uint16_t: a uint32_t is taken as
  // RGB888.
  lgfx::LGFX_Device& gfx() { return gfx_; }

  // What the display draws now, mA: DisplayConfig::milliamps or the
  // estimate, at the brightness of the moment.
  uint16_t milliamps() const;

  // --- the safe area ---------------------------------------------------------
  // Everything readable stays this far from the edges: far enough that the
  // inset corner lies inside the corners' rounding.
  int16_t safeInset() const;
  int16_t safeLeft() const { return safeInset(); }
  int16_t safeTop() const { return safeInset(); }
  int16_t safeRight() const { return width() - safeInset(); }
  int16_t safeBottom() const { return height() - safeInset(); }
  int16_t safeWidth() const { return width() - 2 * safeInset(); }
  int16_t safeHeight() const { return height() - 2 * safeInset(); }

  // For the library: the e-paper's driver, null on any other display.
  detail::EPaperDriver* ePaperDriver() const { return epaper_; }

 protected:
  // An e-paper's (EPaper): its driver and pins, and how many partial
  // refreshes it takes before a full one; 0 lets anydeck decide.
  detail::EPaperDriver* epaper_ = nullptr;
  EPaperPins epaperPins_;
  uint8_t partialsBeforeFull_ = 0;

 private:
  friend class Device;  // for setOwnScreen()
  friend class detail::DisplayHub;

  // Brings up the bus and the panel. False when it could not: no bus left
  // for its pins, no OLED answering on I2C, or no memory for its driver.
  bool begin();
  // The panel's own sleep: its driver stops, its memory keeps the picture.
  void setPanelAwake(bool awake);

  DisplayConfig config_;
  uint16_t panelWidth_ = 0;
  uint16_t panelHeight_ = 0;
  lgfx::LGFX_Device gfx_;
  lgfx::Bus_SPI spi_;
  lgfx::Bus_I2C i2c_;
  lgfx::Panel_Device* panel_ = nullptr;
  uint8_t brightness_ = 0;
  bool begun_ = false;
  bool panelAwake_ = true;
  uint32_t panelWokeMs_ = 0;

  // --- the device's, one of each per display ----------------------------------
  // What the PC sends to this display: made once it has begun, null before.
  detail::Feed* feed_ = nullptr;
  OwnScreen* ownScreen_ = nullptr;
  bool ownScreenChosen_ = false;  // by the sketch, nullptr included
  bool ownScreenShown_ = false;   // neither the PC's picture nor the boot screen
  uint8_t brightnessAwake_ = 0;   // what a wake restores
  bool asleep_ = false;           // after sleepAfterMs on the own screen
};

}  // namespace anydeck
