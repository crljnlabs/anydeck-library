// The boot screen: anydeck's web intro, centred on the display. And the
// waiting screen, where it leaves off.

#pragma once

#include <Arduino.h>

#include "BootArt.h"
#include "Display.h"
#include "OwnScreen.h"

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
// Only the DisplayHub has one, so a device without a display carries none of
// it - the pictures are about 100 KB (Displays.h).
class BootScreen final {
 public:
  // Fills the display with the intro's ground. False when there is no memory
  // for the buffer: the device goes straight to its own screen.
  bool begin(Display& display);
  // Draws the next frame when one is due. The clock starts with the first
  // call, so a slow setup() does not eat into the opening.
  void update();
  // The name is out and the wheel turns.
  bool animationDone() const { return started_ && millis() - startMs_ >= kSettleMs; }
  // How long the wheel has been turning.
  uint32_t waitingMs() const { return animationDone() ? millis() - startMs_ - kSettleMs : 0; }
  // Frees the buffers. What is on the panel stays until something draws.
  void end();

  // The intro's last frame at once, the wheel already turning: for the
  // waiting screen. The buffer is only needed while the logo is put together.
  void beginEnd(Display& display);
  // Turns the wheel when a frame is due.
  void turnWheel();
  // Below the wheel, centred: where the waiting screen's words go.
  int16_t wordsX() const { return wheelX_; }
  int16_t wordsY() const { return wheelY_ + kWheelRadius + kWordsGap; }

  // Room the waiting screen's words take below the wheel: two lines.
  static constexpr int16_t kWordsGap = 12;
  static constexpr int16_t kWordsLine = 18;

 private:
  static constexpr uint32_t kSettleMs = 3280;
  // The loading wheel, and the square it is put together in.
  static constexpr int16_t kWheelRadius = 10;
  static constexpr int16_t kWheelBox = 2 * kWheelRadius + 2;

  // Where logo and wheel go, the same for the intro and the waiting screen.
  void place(Display& display);
  bool allocate();
  void push();
  static int16_t wordColumns(float reveal);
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

// The own screen the library ships, on the first colour display: the logo as
// the boot screen leaves it, the wheel still turning, and below it whether
// anydeck has the device open (Host.h) - "Anydeck verbunden" when it has but
// draws nothing here, as for a device without a screen set up, and that there
// is no connection when it has not. It stays until anydeck draws.
class WaitingScreen final : public OwnScreen {
 public:
  void begin(Display& display) override;
  void update() override;

 private:
  void drawWords();

  BootScreen picture_;
  Display* display_ = nullptr;
  bool shownOpened_ = false;
};

}  // namespace detail
}  // namespace anydeck
