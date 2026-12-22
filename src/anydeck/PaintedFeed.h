// What the PC sends to a one-bit display - an OLED: finished pictures, painted
// as rectangles (PaintedPicture.h), shown on "show".
//
// The PC dithers or thresholds grey itself, so the panel only ever gets
// pixels that are on or off. Packets arrive on the USB task and go into the
// picture under a lock; the main loop copies what was shown and pushes it.

#pragma once

#include <Arduino.h>

#include "Feed.h"
#include "PaintedPicture.h"

namespace anydeck {
namespace detail {

class PaintedFeed final : public Feed {
 public:
  bool begin(Display& display) override;
  void receive(const uint8_t* packet, uint16_t length) override;
  bool update() override;
  int16_t takeBrightness() override;
  void setHeld(bool held) override { held_ = held; }
  bool hasPicture() const override { return everShown_; }
  bool takeOwnScreenRequest() override;
  uint32_t refusedForMemory() const override { return 0; }
  uint32_t dropped() const override { return picture_.dropped(); }

 private:
  void push(bool full);

  Display* display_ = nullptr;
  uint32_t bytes_ = 0;
  uint8_t* shown_ = nullptr;  // the loop's copy of what was shown
  uint16_t* row_ = nullptr;   // one row as RGB565, black or white

  // Written by the USB task under lock_.
  PaintedPicture picture_;
  bool fresh_ = false;
  bool fullPending_ = false;  // an e-paper: the next "show" refreshes all of it
  int16_t brightnessPending_ = -1;
  bool ownScreenPending_ = false;
  portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;

  // --- loop only ------------------------------------------------------------
  bool active_ = false;  // the PC's picture is on the panel
  bool held_ = false;
  bool pushAll_ = false;
  bool everShown_ = false;
  bool fullNext_ = true;  // an e-paper's first picture is a full refresh
};

}  // namespace detail
}  // namespace anydeck
