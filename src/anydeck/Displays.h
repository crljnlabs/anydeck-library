// The device's own displays, as Device reaches them.
//
// Device knows its displays only through this interface, and only
// Device::add(Display&) makes the object behind it (a DisplayHub). So a
// device without a display carries none of the display code: the linker
// drops what nothing makes - LovyanGFX, the feeds, the boot and waiting
// screens, about 40 KB of code and 5 KB of RAM. test/slim checks it.

#pragma once

#include <Arduino.h>

namespace anydeck {

class Display;

namespace detail {

class CapabilityList;

class Displays {
 public:
  // --- putting the device together (global constructor) ---------------------
  // False when there are too many: the display is left out.
  virtual bool add(Display& display) = 0;

  // --- setup() ----------------------------------------------------------------
  // Brings up every display, draws its own screen or the boot screen, and
  // fades them in together.
  virtual void begin() = 0;
  // ", 240x280 display" for each, after the serial log's "anydeck ready".
  virtual void printSizes() const = 0;

  // --- the main loop ----------------------------------------------------------
  // What the inputs did, for the own screens.
  virtual void onKey(uint8_t index, bool pressed) = 0;
  virtual void onEncoderTurn(uint8_t index, int8_t direction, int32_t position) = 0;
  virtual void onEncoderButton(uint8_t index, bool pressed) = 0;
  // Takes what the PC asked for, plays the boot screen and draws. `awake`:
  // the computer does not sleep. True when a display went back to its own
  // screen - that counts as activity for going to sleep.
  virtual bool update(bool awake) = 0;
  // The computer went to sleep: every display dark.
  virtual void suspend() = 0;
  // The computer woke: every display as bright as before.
  virtual void resume() = 0;
  // Each display on its own: asleep after its sleepAfterMs on the own screen,
  // awake again with `activity` or the PC drawing on it. `idleMs`: since the
  // last activity.
  virtual void sleepWhenIdle(bool activity, uint32_t idleMs) = 0;
  // What the displays draw now, mA.
  virtual uint32_t milliamps() const = 0;
  // Every 10 s on the serial log: each display's state and what its feed
  // refused.
  virtual void reportOverSerial() const = 0;

  // --- the USB task -------------------------------------------------------------
  // A capability entry per display.
  virtual void describe(CapabilityList& list) const = 0;
  // A packet of report 0x20 for every display - "show", "own screen" - or
  // for the one numbered `display`.
  virtual void receiveAll(const uint8_t* packet, uint16_t length) = 0;
  virtual void receive(uint8_t display, const uint8_t* packet, uint16_t length) = 0;
};

}  // namespace detail
}  // namespace anydeck
