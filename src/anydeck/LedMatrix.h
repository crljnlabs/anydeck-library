// LED matrices: a panel of LEDs in rows and columns. Over the cable they are
// a display (capability entry 0x02) the PC paints - finished rectangles in the
// display's pixel format (0x0D), shown on "show" - with the shape "LED dots",
// so anydeck draws each pixel as a round dot. In anydeck they are lit like a
// ring or a strip, not drawn on like a display.
//
// The matrix is the part; a panel's driver derives from it and only puts the
// picture on the LEDs. Here: MAX7219 modules (one bit), a WS2812 matrix
// (RGB565) and, in Hub75Matrix.h, a HUB75 panel. Another panel is another
// class deriving from LedMatrix with its own beginPanel() and drawPanel().

#pragma once

#include <Arduino.h>

#include "Capabilities.h"
#include "Leds.h"
#include "MatrixMap.h"
#include "PaintedPicture.h"
#include "Place.h"

namespace anydeck {

namespace detail {
class LedHub;
}

// What a panel's driver tells the part about it.
struct MatrixDescription {
  // What the PC paints, after the rotation.
  uint16_t width = 8;
  uint16_t height = 8;
  uint8_t pixelFormat = detail::kPixelFormatOneBit;
  bool dimmable = false;
  // The rotation the driver applies, quarter turns - told to anydeck.
  uint8_t rotation = 0;
  uint16_t physicalWidthTenthMm = 0;
  uint16_t physicalHeightTenthMm = 0;
  // The colour of a light pixel of a one-bit panel, RGB565.
  uint16_t lightColour = 0xFFFF;
};

// A painted LED matrix. Until the first "show" and after "own screen" it is
// dark.
class LedMatrix : public Placeable<LedMatrix> {
 public:
  LedMatrix(const LedMatrix&) = delete;
  LedMatrix& operator=(const LedMatrix&) = delete;

  uint16_t width() const { return description_.width; }
  uint16_t height() const { return description_.height; }

 protected:
  explicit LedMatrix(const MatrixDescription& description) : description_(description) {}
  virtual ~LedMatrix() = default;

  // --- what a panel's driver provides ----------------------------------------
  // Brings the panel up, from Device::begin(). False if it cannot: it stays
  // dark and the serial log says so.
  virtual bool beginPanel() = 0;
  // Puts the whole picture on the LEDs: width x height in the pixel format,
  // laid out as PaintedPicture.h says, every colour to be dimmed to
  // level / 255 for the power. False while the panel is still busy with the
  // last: it is asked again.
  virtual bool drawPanel(const uint8_t* frame, uint8_t level) = 0;
  // The brightness the PC set (0x04), 0..255, 0 off - for a panel described
  // as dimmable.
  virtual void setPanelBrightness(uint8_t brightness) { (void)brightness; }
  // What a picture would draw undimmed, mA, if the panel's LEDs count toward
  // the power the device keeps to; 0 if they do not.
  virtual uint32_t milliampsFor(const uint8_t* frame) const {
    (void)frame;
    return 0;
  }

  const MatrixDescription& description() const { return description_; }

 private:
  friend class detail::LedHub;

  detail::DisplayEntry entry(uint8_t index) const;
  bool begin();
  // From the USB task: paint, data, clear and brightness for this display.
  void receive(const uint8_t* packet, uint16_t length);
  void show();
  void dark();
  // From the main loop, as LedGroup's.
  bool take();
  uint32_t milliamps() const { return milliamps_; }
  bool light(uint8_t level);
  bool lightDark();
  // The brightness the PC set since the last call, or -1.
  int16_t takeBrightness();
  // Sets it on the panel; what the picture draws is counted anew.
  void setBrightness(uint8_t brightness);

  MatrixDescription description_;
  bool ready_ = false;
  detail::PaintedPicture picture_;
  uint8_t* lit_ = nullptr;
  uint8_t* dark_ = nullptr;
  bool fresh_ = false;            // under lock_
  int16_t brightnessPending_ = -1;  // under lock_
  uint32_t milliamps_ = 0;
  portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
};

// --- MAX7219 -----------------------------------------------------------------------

// How the dots of a module are wired to the MAX7219, by the names MD_MAX72XX
// gives the usual boards. A picture that comes out mirrored or upside down
// wants another one, or another rotation.
enum class Max7219Module : uint8_t {
  kFc16,      // the blue 4-in-1 boards, FC-16
  kParola,    // the Parola boards
  kGeneric,   // the single modules with the chip under the dots
  kIcStation, // ICStation kits
};

struct Max7219Config {
  int8_t dataPin = -1;   // DIN
  int8_t clockPin = -1;  // CLK
  int8_t csPin = -1;     // CS (LOAD)
  // 8 x 8 modules in one chain, side by side: four make 32 x 8.
  uint8_t modules = 4;
  Max7219Module module = Max7219Module::kFc16;
  // The first module, at DIN, is on the right - as on the FC-16 boards.
  bool inputRight = true;
  // Quarter turns clockwise; 1 and 3 stand the chain on end (8 x 32).
  uint8_t rotation = 0;
  // From one dot to the next, tenths of a millimetre: 4 mm on the usual
  // 32 mm modules.
  uint16_t pitchTenthMm = 40;
  // Until the PC sets one: 0..255, the MAX7219's 16 steps.
  uint8_t brightness = 64;
  // What its dots look like in anydeck, RGB565: red.
  uint16_t lightColour = detail::rgb565(255, 0, 0);
};

// MAX7219 8 x 8 modules in a chain: one bit a dot, dimmable in 16 steps for
// all dots at once. Driven over three GPIOs, bit by bit - no SPI bus taken.
// Its dots count toward the LEDs' power, about 5 mA a lit dot at full
// brightness (a module all lit: 310 mA), and are dimmed with the rest when
// the power runs short.
class Max7219Matrix : public LedMatrix {
 public:
  explicit Max7219Matrix(const Max7219Config& config);

 protected:
  bool beginPanel() override;
  bool drawPanel(const uint8_t* frame, uint8_t level) override;
  void setPanelBrightness(uint8_t brightness) override;
  uint32_t milliampsFor(const uint8_t* frame) const override;

 private:
  void sendAll(uint8_t reg, uint8_t value);
  void send(uint8_t reg, const uint8_t* values);
  // The intensity register for the brightness set, dimmed to `level`.
  void sendIntensity(uint8_t level);

  Max7219Config config_;
  detail::Max7219Wiring wiring_;
  uint8_t brightness_ = 0;    // as the PC set it, 0..255
  int16_t intensity_ = -1;    // in the register, 0..15, or 0x100 shut down; -1 unknown
  uint8_t level_ = 255;       // the power's dimming, last drawn
  static constexpr uint8_t kMaxModules = 16;
  uint8_t digits_[kMaxModules][8] = {};
};

// --- WS2812 matrix -----------------------------------------------------------------

struct Ws2812MatrixConfig {
  int8_t pin = -1;
  // As the panel lies: LEDs across and down.
  uint16_t width = 8;
  uint16_t height = 8;
  // How the LEDs are wired, LED 0 at the data pin: along rows (or down
  // columns, as many 8 x 32 panels are), every other one backwards when the
  // wiring snakes, starting in the top left unless said otherwise.
  bool columns = false;
  bool serpentine = true;
  bool startRight = false;
  bool startBottom = false;
  ColourOrder order = ColourOrder::kGRB;
  // From one LED to the next, tenths of a millimetre; 0 unknown.
  uint16_t pitchTenthMm = 0;
};

// A WS2812 matrix: any colour on every dot. Its LEDs count toward the power
// like a ring's or a strip's.
class Ws2812Matrix : public LedMatrix {
 public:
  explicit Ws2812Matrix(const Ws2812MatrixConfig& config);

 protected:
  bool beginPanel() override;
  bool drawPanel(const uint8_t* frame, uint8_t level) override;
  uint32_t milliampsFor(const uint8_t* frame) const override;

 private:
  Ws2812MatrixConfig config_;
  detail::MatrixWiring wiring_;
  detail::Ws2812Chain chain_;
  uint8_t* colours_ = nullptr;  // red, green, blue per LED, in wiring order
};

}  // namespace anydeck
