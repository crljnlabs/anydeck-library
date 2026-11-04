// An SPI display through TFT_eSPI.

#pragma once

#include <Arduino.h>
#include <TFT_eSPI.h>

namespace anydeck {

// What the firmware knows about the panel at run time. The driver, the SPI
// pins, the panel's size and the SPI speed are compile-time settings of
// TFT_eSPI: build flags, see the README.
struct DisplayConfig {
  // TFT_eSPI's setRotation(): 0 and 2 portrait, 1 and 3 landscape. Reported to
  // the PC as the rotation the firmware already applies.
  uint8_t rotation = 0;

  // The backlight's pin, driven with PWM so the PC can dim it. -1 when the
  // backlight is wired to power and cannot be dimmed; anydeck then offers no
  // brightness. Do not name this pin as TFT_BL in the build flags: TFT_eSPI
  // would switch it with a plain digitalWrite and fight the PWM.
  int8_t backlightPin = -1;

  // The rounding of the glass's corners, in pixels: the outermost pixels sit
  // behind it. The PC keeps what matters out of there.
  uint8_t cornerRadius = 0;

  // The visible area in tenths of a millimetre, after the rotation. 0 is
  // unknown.
  uint16_t physicalWidthTenthMm = 0;
  uint16_t physicalHeightTenthMm = 0;

  // What the display draws at full brightness, mA - its backlight above all.
  // 0: estimated from its pixels, about 10 mA plus 1 mA for every 2000 (a
  // 240 x 280 panel: 44 mA). It counts against what the LEDs may draw, at the
  // brightness of the moment.
  uint16_t milliamps = 0;

  // The backlight fades in to this at the start, over fadeInMs.
  uint8_t brightness = 220;
  uint16_t fadeInMs = 400;

  // While the device shows its own screen, the display goes to sleep after
  // this long without a key, a turn or a picture from the PC; the next one
  // wakes it. 0 keeps it on. While the PC draws, the PC decides.
  uint32_t sleepAfterMs = 0;

  // The boot screen: anydeck's logo turning to face you and the name coming
  // out, then a loading wheel until the PC's first picture.
  bool bootScreen = true;
};

// Owns the panel, its orientation and its backlight, and hands out the
// TFT_eSPI instance for drawing. What the PC sends is drawn by the library;
// the device's own screen (OwnScreen) draws through tft().
class Display {
 public:
  explicit Display(const DisplayConfig& config) : config_(config) {}

  const DisplayConfig& config() const { return config_; }

  // The panel as the firmware addresses it, after the rotation. TFT_WIDTH and
  // TFT_HEIGHT describe the panel unrotated, so the odd rotations swap them.
  // Known before begin(): the PC may ask before setup() ran.
  int16_t width() const { return config_.rotation % 2 == 1 ? TFT_HEIGHT : TFT_WIDTH; }
  int16_t height() const { return config_.rotation % 2 == 1 ? TFT_WIDTH : TFT_HEIGHT; }

  bool dimmable() const { return config_.backlightPin >= 0; }

  // 0 = off, 255 = full brightness. 0 also puts the panel itself to sleep,
  // and anything above 0 wakes it; it keeps its picture meanwhile.
  void setBrightness(uint8_t brightness);
  uint8_t brightness() const { return brightness_; }
  // Ramps the backlight to `target` over `durationMs`, blocking.
  void fadeBrightness(uint8_t target, uint16_t durationMs);

  TFT_eSPI& tft() { return tft_; }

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

 private:
  friend class Device;

  void begin();
  // The panel's own sleep: its driver stops, its memory keeps the picture.
  void setPanelAwake(bool awake);

  DisplayConfig config_;
  TFT_eSPI tft_;
  uint8_t brightness_ = 0;
  bool begun_ = false;
  bool panelAwake_ = true;
  uint32_t panelWokeMs_ = 0;
};

}  // namespace anydeck
