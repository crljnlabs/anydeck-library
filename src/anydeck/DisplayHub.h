// The device's own displays: their feeds, own screens, the boot screen and
// sleep. Made only by Device::add(Display&) - Displays.h says why.

#pragma once

#include <Arduino.h>

#include "BootScreen.h"
#include "Display.h"
#include "Displays.h"
#include "Layout.h"

namespace anydeck {
namespace detail {

class DisplayHub final : public Displays {
 public:
  bool add(Display& display) override;

  void begin() override;
  void printSizes() const override;

  void onKey(uint8_t index, bool pressed) override;
  void onEncoderTurn(uint8_t index, int8_t direction, int32_t position) override;
  void onEncoderButton(uint8_t index, bool pressed) override;
  bool update(bool awake) override;
  void suspend() override;
  void resume() override;
  void sleepWhenIdle(bool activity, uint32_t idleMs) override;
  uint32_t milliamps() const override;
  void reportOverSerial() const override;

  void describe(CapabilityList& list) const override;
  void receiveAll(const uint8_t* packet, uint16_t length) override;
  void receive(uint8_t display, const uint8_t* packet, uint16_t length) override;

 private:
  // What a display shows while the PC does not draw on it.
  void showOwnScreen(Display& display);
  void applyPcBrightness(Display& display, bool awake);
  // True when it ended.
  bool updateBoot();
  void endBoot();

  Display* displays_[kMaxDisplays] = {};
  uint8_t count_ = 0;
  BootScreen boot_;
  WaitingScreen waitingScreen_;
  Display* bootDisplay_ = nullptr;  // while the boot screen is on it
};

}  // namespace detail
}  // namespace anydeck
