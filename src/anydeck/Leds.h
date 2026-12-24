// LED groups: a ring or a strip the PC lights LED by LED, through report
// 0x20 (packets 0x10 colours and 0x11 fill, shown on "show").
//
// A group is the part; a chip's driver derives from it and only writes the
// colours out. The WS2812 family (WS2812, WS2812B, SK6812, also RGBW) is the
// driver here; another chip - an APA102, say - is another class deriving from
// LedGroup with its own beginChip() and writeChip().

#pragma once

#include <Arduino.h>

#include "Capabilities.h"
#include "LedBuffer.h"
#include "Place.h"

namespace anydeck {

namespace detail {
class LedHub;
}

enum class LedShape : uint8_t {
  kLine = detail::kLedShapeLine,
  kRing = detail::kLedShapeRing,
};

// What a group's LEDs show: what the PC sends per LED.
enum class LedColour : uint8_t {
  kRgb = detail::kLedColourRgb,    // red, green, blue
  kMono = detail::kLedColourMono,  // brightness only: a single-colour strip
  kRgbw = detail::kLedColourRgbw,  // red, green, blue and a white LED
};

// The order a chip takes the colours in. anydeck always sends red first; a
// WS2812 wants green first.
enum class ColourOrder : uint8_t { kRGB, kRBG, kGRB, kGBR, kBRG, kBGR };

// What anydeck is told about a group, besides how many LEDs and what colour.
struct LedLayout {
  uint16_t count = 1;
  LedShape shape = LedShape::kLine;
  // Ring: where LED 0 sits, in degrees; 0° is to the right, counted
  // clockwise - 270 is at the top.
  uint16_t startAngle = 270;
  // Ring: the LEDs count anticlockwise. Line: from the right.
  bool reversed = false;
  // Ring: the diameter of the circle the LEDs sit on; line: from the first LED
  // to the last. Tenths of a millimetre, 0 unknown.
  uint16_t sizeTenthMm = 0;
  // The shortest time between two pictures, ms; 0 is 33 ms (30 a second).
  uint8_t minFrameMs = 0;
  // A brightness-only strip's light, RGB565 - only for anydeck's picture.
  uint16_t lightColour = 0xFFFF;
};

// A ring or strip the PC lights LED by LED. Until the first "show" and after
// "own screen" it is dark. Its current counts toward the power the device
// keeps to (PowerSource): when the LEDs would draw more, every LED of the
// device is dimmed evenly.
class LedGroup : public Placeable<LedGroup> {
 public:
  LedGroup(const LedGroup&) = delete;
  LedGroup& operator=(const LedGroup&) = delete;

  uint16_t count() const { return layout_.count; }
  LedColour colour() const { return colour_; }
  uint8_t bytesPerLed() const;

 protected:
  LedGroup(LedColour colour, const LedLayout& layout) : colour_(colour), layout_(layout) {}
  virtual ~LedGroup() = default;

  // --- what a chip's driver provides -----------------------------------------
  // Brings the chip up, from Device::begin(). False if it cannot: the group
  // stays dark and the serial log says so.
  virtual bool beginChip() = 0;
  // Writes every LED: count() colours, red, green, blue (, white) each - one
  // byte for brightness only - every value to be dimmed to level / 255. False
  // while the chip is still busy with the last: it is asked again.
  virtual bool writeChip(const uint8_t* colours, uint8_t level) = 0;
  // Whether its LEDs count toward the power the device keeps to.
  virtual bool countsTowardPower() const { return true; }
  // How long writing every LED takes, ms - told to anydeck when longer than
  // a picture at 30 a second.
  virtual uint16_t writeMs() const { return 0; }
  // Whether the last write was dithered: then the hub writes again as soon
  // as it can, so that each LED shows its in-between value on average.
  virtual bool dithers() const { return false; }

 private:
  friend class detail::LedHub;

  detail::LedGroupEntry entry(uint8_t index) const;
  bool begin();
  // From the USB task.
  void receive(const uint8_t* packet, uint16_t length);
  void show();
  void dark();
  // From the main loop: what is shown now, if it changed since the last
  // call; its undimmed current is estimated then.
  bool take();
  uint32_t milliamps() const { return milliamps_; }
  // From the main loop: lights what was taken, dimmed. False while the chip
  // is busy.
  bool light(uint8_t level);
  bool lightDark();

  LedColour colour_;
  LedLayout layout_;
  bool ready_ = false;
  detail::LedBuffer buffer_;
  uint8_t* lit_ = nullptr;   // what the main loop lights, undimmed
  uint8_t* dark_ = nullptr;  // all zero, for the computer's sleep
  bool fresh_ = false;       // under lock_
  uint32_t milliamps_ = 0;
  portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
};

namespace detail {

// Sends colours to a chain of WS2812-type LEDs through the ESP32's RMT, in
// the background: the loop does not wait for the bits to go out.
class Ws2812Chain {
 public:
  // Takes an RMT channel for the pin; the ESP32-S3 has four.
  bool begin(int8_t pin, uint32_t leds, uint8_t bytesPerLed);
  bool busy() const;
  // `colours` red, green, blue (, white) per LED, sent in `order` with white
  // last, every value dimmed to level / 255. False while the last is still
  // going out.
  bool write(const uint8_t* colours, ColourOrder order, uint8_t level);
  // How long writing that many LEDs takes, ms: about 30 µs an RGB LED.
  static uint16_t writeMs(uint32_t leds, uint8_t bytesPerLed);
  // Whether the last write left a value between two steps, see write().
  bool dithering() const { return dithering_; }

 private:
  int8_t pin_ = -1;
  uint32_t leds_ = 0;
  uint8_t bytesPerLed_ = 3;
  void* symbols_ = nullptr;  // rmt_data_t, in internal RAM: the RMT reads it while sending
  uint8_t* rests_ = nullptr;  // per value, what dimming left over last time, in 1/255
  bool dithering_ = false;
  bool begun_ = false;
};

}  // namespace detail

// A WS2812, WS2812B or SK6812 ring or strip on one data pin. LEDs count from
// the data pin; colour order and white as the chip has them.
struct Ws2812Config {
  int8_t pin = -1;
  uint16_t count = 1;
  LedShape shape = LedShape::kLine;
  uint16_t startAngle = 270;
  bool reversed = false;
  uint16_t sizeTenthMm = 0;
  // GRB for a WS2812/WS2812B and an SK6812 RGB; an SK6812 RGBW is GRB with
  // `white`.
  ColourOrder order = ColourOrder::kGRB;
  // RGBW: a white LED as well, sent after the three colours.
  bool white = false;
  uint8_t minFrameMs = 0;
};

class Ws2812 : public LedGroup {
 public:
  explicit Ws2812(const Ws2812Config& config);

 protected:
  bool beginChip() override;
  bool writeChip(const uint8_t* colours, uint8_t level) override;
  uint16_t writeMs() const override { return detail::Ws2812Chain::writeMs(config_.count, bytesPerLed()); }
  bool dithers() const override { return chain_.dithering(); }

 private:
  Ws2812Config config_;
  detail::Ws2812Chain chain_;
};

#ifdef PIN_RGB_LED
// The development board's own RGB LED - a WS2812 on the pin the board
// definition names (GPIO48 on an ESP32-S3-DevKitC): a group of one.
class BoardLed : public Ws2812 {
 public:
  explicit BoardLed(ColourOrder order = ColourOrder::kGRB)
      : Ws2812({.pin = PIN_RGB_LED, .count = 1, .order = order}) {}
};
#endif

}  // namespace anydeck
