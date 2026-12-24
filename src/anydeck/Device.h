// The device: everything anydeck's device contract asks for.

#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <USBHID.h>
#include <esp_system.h>

#include <atomic>

#include "AnalogInput.h"
#include "Display.h"
#include "Displays.h"
#include "Firmware.h"
#include "Key.h"
#include "Lamp.h"
#include "Layout.h"
#include "LedHub.h"
#include "LedMatrix.h"
#include "Leds.h"
#include "OwnScreen.h"
#include "Places.h"
#include "RotaryEncoder.h"
#include "PowerSource.h"

namespace anydeck {

// Who the device is over USB.
struct Identity {
  // Who made the device - you, not the chip's maker.
  const char* manufacturer = nullptr;
  // What anydeck calls a new device until somebody renames it.
  const char* product = nullptr;
  // 0 keeps the board's own: Espressif's 0x303A and 0x1001 on an ESP32-S3.
  // anydeck does not pick devices by them; the serial number tells units
  // apart.
  uint16_t vendorId = 0;
  uint16_t productId = 0;
  // nullptr keeps the chip's MAC address, which is unique per unit - what the
  // contract asks for. Only set it when you have something better.
  const char* serialNumber = nullptr;
  // While the computer sleeps, a key or a turn wakes it - if the computer
  // allows it, which it decides when it goes to sleep.
  bool canWakeComputer = false;
  // What this firmware is, so anydeck picks the right file and knows about
  // updates: ANYDECK_FIRMWARE(...), see Firmware.h. nullptr says nothing.
  const char* firmware = nullptr;
};

// The device as anydeck sees it.
//
// Declare it as a global, after its parts, and hand it every part:
//
//   anydeck::Key key1(7);
//   anydeck::RotaryEncoder knob(12, 13, 11);
//   Anydeck device({.manufacturer = "me", .product = "my-pad"}, key1, knob);
//
// A global, and the parts in its constructor rather than added in setup():
// the Arduino core starts USB before setup() runs, and the PC reads what the
// device is made of the moment it is plugged in. The order of the parts is
// the order of the buttons anydeck sees: keys, encoders and toggle switches
// each in the order given. Displays, LED groups, LED matrices and lamps are
// numbered in the order given too, each kind on its own.
//
// Where a part sits on the device goes in here too - key1.at(0, 0), see
// Place.h - and anydeck shows the device built that way from the start.
class Device : public USBHIDDevice {
 public:
  template <typename... Parts>
  explicit Device(const Identity& identity, Parts&... parts) : identity_(identity) {
    (add(parts), ...);
    finish();
  }

  // Call from setup(): brings up the displays and the inputs, and restores
  // which buttons report at once.
  void begin();
  // Call from loop(), and keep the loop free of long waits: it reads the
  // inputs, reports them, and draws what the PC sent.
  void loop();

  // What `display` shows while the PC does not draw on it. The first colour
  // display shows the library's waiting screen unless set - the logo and
  // whether anydeck is connected - the others stay dark;
  // nullptr leaves it dark. One screen object per display. Call before
  // begin().
  void setOwnScreen(Display& display, OwnScreen* screen) {
    display.ownScreen_ = screen;
    display.ownScreenChosen_ = true;
  }

  // Once a serial monitor is open, and every 10 s while it is: why the chip
  // started, how much memory is free, what the display feed refused. On by
  // default.
  void setSerialReport(bool on) { serialReport_ = on; }

  // True while the PC listens.
  bool connected() { return hid_.ready(); }

  // --- USBHIDDevice: called on the USB task ---------------------------------
  uint16_t _onGetDescriptor(uint8_t* buffer) override;
  uint16_t _onGetFeature(uint8_t reportId, uint8_t* buffer, uint16_t length) override;
  void _onOutput(uint8_t reportId, const uint8_t* buffer, uint16_t length) override;
  void _onSetFeature(uint8_t reportId, const uint8_t* buffer, uint16_t length) override;

 private:
  void add(Key& key);
  void add(RotaryEncoder& encoder);
  void add(ToggleSwitch& toggle);
  void add(Potentiometer& analog) { addAnalog(analog, analog.place()); }
  void add(Fader& analog) { addAnalog(analog, analog.place()); }
  void add(Display& display);
  void add(LedGroup& group);
  void add(LedMatrix& matrix);
  void add(detail::LampBase& lamp);
  void add(PowerSource& source);
  void addAnalog(detail::AnalogInput& analog, const detail::Place& place);
  // Builds the report descriptor and registers the interface and the names.
  void finish();

  // Report 0x01's payload as things stand, rotation left at 0.
  void currentState(uint8_t* buffer) const;
  // Sends report 0x01 if anything changed and the PC listens.
  void report();
  // Sends report 0x12 when what the LEDs draw changed.
  void reportPower();

  // A packet of report 0x20, to a display, the LEDs, or all of them.
  void receiveDisplayPacket(const uint8_t* packet, uint16_t length);

  uint16_t capabilities(uint8_t* buffer, uint16_t length) const;
  // Bit n of the fast-buttons report to the parts, button n + 1.
  void applyFastButtons(const uint8_t* mask);
  void storeFastButtons(const uint8_t* mask);
  void reportOverSerial();

  // --- sleep ------------------------------------------------------------------
  // Awake - each display going to sleep on its own after its sleepAfterMs on
  // the own screen - or the whole device frugal while the computer has
  // suspended the USB bus.
  enum class Power : uint8_t { kAwake, kSuspended };
  void updatePower(bool activity);
  // What the displays draw now, mA: less for the LEDs.
  uint32_t displayMilliamps() const;

  Identity identity_;

  Key* keys_[kMaxKeys] = {};
  RotaryEncoder* encoders_[kMaxEncoders] = {};
  ToggleSwitch* toggles_[kMaxToggles] = {};
  ToggleSwitch* threeWays_[kMaxToggles] = {};
  detail::AnalogInput* analogs_[kMaxAnalogs] = {};
  // The displays, made by add(Display&): null on a device without one, which
  // then carries none of the display code (Displays.h).
  detail::Displays* displays_ = nullptr;
  uint8_t displayCount_ = 0;
  detail::Layout layout_;
  // Where the parts sit, as far as the sketch says.
  detail::PartPlaces places_;
  // Parts beyond the limits, named in the serial log at begin().
  uint8_t leftOut_ = 0;
  // Places the capability report has no room for: set by the USB task when
  // the PC asks, named in the serial report.
  mutable std::atomic<uint8_t> placesLeftOut_{0};

  uint8_t descriptor_[kMaxDescriptor] = {};
  uint16_t descriptorLength_ = 0;

  USBHID hid_;
  detail::LedHub leds_;
  // USB task only: where data packets go - the display the last piece or
  // kept picture went to, the LEDs after a paint on a matrix, or nowhere.
  static constexpr int8_t kDataToLeds = -2;
  static constexpr int8_t kDataNowhere = -1;
  int8_t dataTo_ = kDataNowhere;
  // USB task only: the page of the capability report the PC asks for next.
  uint8_t capabilityPage_ = 0;
  bool serialReport_ = true;

  // --- report 0x01 (main loop) ----------------------------------------------
  // Detents since the last report, per encoder. Accumulates, so nothing is
  // lost between two reports even when a knob is spun quickly.
  int16_t pendingRotation_[kMaxEncoders] = {};
  uint8_t sent_[63] = {};
  bool everSent_ = false;

  // --- report 0x11 ----------------------------------------------------------
  // Written by the USB task when the PC sets it, read by the main loop, both
  // under lock_.
  uint8_t fastButtons_[kFastButtonBytes] = {};
  bool fastChanged_ = false;
  portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
  Preferences settings_;

  esp_reset_reason_t startedBecause_ = ESP_RST_UNKNOWN;

  Power power_ = Power::kAwake;
  uint32_t lastActivityMs_ = 0;
  uint32_t cpuMhzAwake_ = 240;
};

}  // namespace anydeck
