// What a device is made of, as the USB side sees it, and the report
// descriptor built from that.
//
// Kept free of Arduino so it compiles on a PC too: test/descriptor checks the
// bytes there.

#pragma once

#include <stdint.h>

namespace anydeck {

// How many parts of each kind one device takes. Input report 0x01 has to fit
// into one 63 byte report, and every button has to fit into the fast-buttons
// report; these limits keep both well inside.
constexpr uint8_t kMaxKeys = 32;
constexpr uint8_t kMaxEncoders = 4;
constexpr uint8_t kMaxToggles = 16;
constexpr uint8_t kMaxAnalogs = 8;
constexpr uint8_t kMaxButtons = kMaxKeys + kMaxEncoders + kMaxToggles;
constexpr uint8_t kFastButtonBytes = (kMaxButtons + 7) / 8;

// Report ids, as the device contract names them.
constexpr uint8_t kReportInput = 0x01;
constexpr uint8_t kReportCapabilities = 0x10;
constexpr uint8_t kReportFastButtons = 0x11;
constexpr uint8_t kReportDisplay = 0x20;

// Room for the largest descriptor the limits above allow.
constexpr uint16_t kMaxDescriptor = 512;

namespace detail {

// Generic Desktop usages of an analog input.
constexpr uint8_t kUsageSlider = 0x36;
constexpr uint8_t kUsageDial = 0x37;

struct Layout {
  uint8_t keys = 0;
  uint8_t encoders = 0;
  bool encoderHasButton[kMaxEncoders] = {};
  uint8_t toggles = 0;
  uint8_t analogs = 0;
  uint8_t analogUsage[kMaxAnalogs] = {};
  bool display = false;

  // Buttons are numbered in the descriptor's order: the keys, then the
  // encoders' clicks, then the toggle switches. Bit n of the fast-buttons
  // report stands for button n + 1.
  uint8_t buttons() const;
  uint8_t encoderButtons() const;
  uint8_t fastButtonBytes() const { return static_cast<uint8_t>((buttons() + 7) / 8); }

  // Bytes of report 0x01 after its id.
  uint8_t inputLength() const;

  // Where each part sits in report 0x01.
  uint8_t keysOffset() const { return 0; }
  uint8_t encoderOffset(uint8_t encoder) const;  // its click byte, or its turn when it has none
  uint8_t togglesOffset() const;
  uint8_t analogOffset(uint8_t analog) const;
};

// Writes the report descriptor; returns its length.
uint16_t buildDescriptor(const Layout& layout, uint8_t* out);

}  // namespace detail
}  // namespace anydeck
