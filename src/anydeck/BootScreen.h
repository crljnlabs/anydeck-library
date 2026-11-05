// The boot screen: anydeck's web intro, centred on the display.

#pragma once

#include <Arduino.h>

#include "BootArt.h"
#include "Display.h"

namespace anydeck {
namespace detail {

// The logo is there, still; the cap settles onto the stem and the key turns
// to face you; the name comes out from behind it, the key stepping aside so
// the two stay centred; then a loading wheel turns below until the device
// stops waiting. The timing is the web intro's (frontend
// components/Intro/Intro.jsx), without its travel into the corner.
//
// Drawn from the main loop a frame at a time, never waiting: inputs and USB
// keep running while it plays. Each frame is put together in a buffer the
// size of the logo's area and pushed in one go, so nothing flickers.
//
// The device reaches it through Boot, so a device without a display carries
// none of it: only Device::add(Display&) makes one, and the linker drops what
// nothing makes - the pictures are about 100 KB.
class Boot {
 public:
  // Fills the display with the intro's ground. False when there is no memory
  // for the buffer: the device goes straight to its own screen.
  virtual bool begin(Display& display) = 0;
  // Draws the next frame when one is due. The clock starts with the first
  // call, so a slow setup() does not eat into the opening.
  virtual void update() = 0;
  // The name is out and the wheel turns.
  virtual bool animationDone() const = 0;
  // How long the wheel has been turning.
  virtual uint32_t waitingMs() const = 0;
  // Frees the buffers. What is on the panel stays until something draws.
  virtual void end() = 0;

 protected:
  ~Boot() = default;
};

class BootScreen final : public Boot {
 public:
  bool begin(Display& display) override;
  void update() override;
  bool animationDone() const override { return started_ && millis() - startMs_ >= kSettleMs; }
  uint32_t waitingMs() const override { return animationDone() ? millis() - startMs_ - kSettleMs : 0; }
  void end() override;

 private:
  static constexpr uint32_t kSettleMs = 3280;
  // The loading wheel, and the square it is put together in.
  static constexpr int16_t kWheelRadius = 10;
  static constexpr int16_t kWheelBox = 2 * kWheelRadius + 2;

  void compose(const boot_art::Image& key, int16_t wordColumns, uint8_t opacity, int16_t aside);
  void drawWheel(uint32_t at);

  Display* display_ = nullptr;
  uint16_t* buffer_ = nullptr;
  // The logo's area on the display.
  int16_t left_ = 0, top_ = 0, width_ = 0, height_ = 0;
  // The key's box with the word still in, and where the key steps to.
  int16_t keyX_ = 0, keyY_ = 0;
  int16_t asideFinal_ = 0;
  // The wheel's centre, and its square.
  int16_t wheelX_ = 0, wheelY_ = 0;
  uint16_t wheel_[kWheelBox * kWheelBox] = {};

  bool started_ = false;
  uint32_t startMs_ = 0;
  uint32_t lastFrameMs_ = 0;
  // What the last frame showed, so a hold costs nothing.
  const boot_art::Image* shownKey_ = nullptr;
  int16_t shownWord_ = -1;
  int16_t shownAside_ = 0;
  uint8_t shownOpacity_ = 0;
};

}  // namespace detail
}  // namespace anydeck
