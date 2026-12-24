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
constexpr uint8_t kMaxToggles = 16;  // with two positions and three together
constexpr uint8_t kMaxAnalogs = 8;
constexpr uint8_t kMaxDisplays = 4;
// Lamps the PC writes as output reports of their own (Lamp, RgbLamp).
constexpr uint8_t kMaxLamps = 8;
constexpr uint8_t kMaxButtons = kMaxKeys + kMaxEncoders + kMaxToggles;
constexpr uint8_t kFastButtonBytes = (kMaxButtons + 7) / 8;

// Report ids, as the device contract names them.
constexpr uint8_t kReportInput = 0x01;
constexpr uint8_t kReportCapabilities = 0x10;
constexpr uint8_t kReportFastButtons = 0x11;
constexpr uint8_t kReportPower = 0x12;
constexpr uint8_t kReportDisplay = 0x20;
// Lamp n is written as output report kReportFirstLamp + n: one report each,
// so writing one changes no other.
constexpr uint8_t kReportFirstLamp = 0x02;

// Input report 0x12, what the LEDs draw: its bytes after the id.
constexpr uint8_t kPowerReportBytes = 10;

// Room for the largest descriptor the limits above allow.
constexpr uint16_t kMaxDescriptor = 768;

namespace detail {

// Generic Desktop usages of an analog input.
constexpr uint8_t kUsageSlider = 0x36;
constexpr uint8_t kUsageDial = 0x37;
// LED page usages (HID Usage Tables, LED page 0x08) that name a lamp.
constexpr uint8_t kUsageGenericIndicator = 0x4B;
constexpr uint8_t kUsageRedChannel = 0x53;

// What a lamp is, as the PC writes it.
enum class LampKind : uint8_t {
  kOnOff,     // one bit
  kDimmable,  // 0..255
  kRgb,       // red, green, blue, 0..255 each
};

struct Layout {
  uint8_t keys = 0;
  uint8_t encoders = 0;
  bool encoderHasButton[kMaxEncoders] = {};
  uint8_t toggles = 0;
  // Toggle switches with three positions: a 2-bit value each, after the
  // two-position ones.
  uint8_t threeWays = 0;
  uint8_t analogs = 0;
  uint8_t analogUsage[kMaxAnalogs] = {};
  // Output report 0x20: a display, LED groups or LED matrices.
  bool display = false;
  uint8_t lamps = 0;
  LampKind lampKind[kMaxLamps] = {};
  // Input report 0x12: there are LED groups or LED matrices.
  bool ledPower = false;

  // Buttons are numbered in the descriptor's order: the keys, then the
  // encoders' clicks, then the toggle switches, then the three-position
  // switches - one button number each. Bit n of the fast-buttons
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
  uint8_t threeWaysOffset() const;  // two bits each, four to a byte
  uint8_t analogOffset(uint8_t analog) const;

  // Bytes of lamp n's output report after its id.
  uint8_t lampBytes(uint8_t lamp) const { return lampKind[lamp] == LampKind::kRgb ? 3 : 1; }
};

// Writes the report descriptor; returns its length.
uint16_t buildDescriptor(const Layout& layout, uint8_t* out);

}  // namespace detail
}  // namespace anydeck
