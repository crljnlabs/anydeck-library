// Checks the generated report descriptor on a PC, no board needed:
//
//   c++ -std=c++17 -I src test/descriptor/descriptor_test.cpp src/anydeck/Layout.cpp -o /tmp/descriptor_test && /tmp/descriptor_test
//
// Six keys, one encoder with a click and a display have to give exactly the
// crljn keypad's descriptor from before the library: anydeck names every
// element after its usages, so a changed byte can make a known device a
// different one.

#include <stdio.h>
#include <string.h>

#include "anydeck/Layout.h"

using anydeck::detail::Layout;

namespace {

const uint8_t kKeypad[] = {
    0x06, 0x00, 0xFF, 0x09, 0x01, 0xA1, 0x01, 0x85, 0x01,
    // keys
    0x06, 0x00, 0xFF, 0x09, 0x02, 0xA1, 0x00, 0x05, 0x09, 0x19, 0x01, 0x29, 0x06, 0x15, 0x00,
    0x25, 0x01, 0x75, 0x01, 0x95, 0x06, 0x81, 0x02, 0x75, 0x02, 0x95, 0x01, 0x81, 0x03, 0xC0,
    // encoder
    0x06, 0x00, 0xFF, 0x09, 0x03, 0xA1, 0x00, 0x05, 0x09, 0x09, 0x07, 0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x01, 0x81, 0x02, 0x75, 0x07, 0x95, 0x01, 0x81, 0x03, 0x05, 0x01, 0x09,
    0x37, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06, 0xC0,
    // capabilities
    0x85, 0x10, 0x06, 0x00, 0xFF, 0x09, 0x10, 0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95,
    0x3F, 0xB1, 0x02,
    // fast buttons
    0x85, 0x11, 0x09, 0x11, 0x75, 0x08, 0x95, 0x01, 0xB1, 0x02,
    // display
    0x85, 0x20, 0x09, 0x20, 0x75, 0x08, 0x95, 0x3F, 0x91, 0x02,
    0xC0,
};

// One key, then an LED of each kind and the report of what the LEDs draw:
// a lamp on and off, a dimmable one, an RGB one - each an output report of
// its own - and input report 0x12 after the display data.
const uint8_t kLamps[] = {
    0x06, 0x00, 0xFF, 0x09, 0x01, 0xA1, 0x01, 0x85, 0x01,
    // the key
    0x06, 0x00, 0xFF, 0x09, 0x02, 0xA1, 0x00, 0x05, 0x09, 0x19, 0x01, 0x29, 0x01, 0x15, 0x00,
    0x25, 0x01, 0x75, 0x01, 0x95, 0x01, 0x81, 0x02, 0x75, 0x07, 0x95, 0x01, 0x81, 0x03, 0xC0,
    // lamp, on and off: report 2, Generic Indicator, one bit
    0x85, 0x02, 0x06, 0x00, 0xFF, 0x09, 0x06, 0xA1, 0x00, 0x05, 0x08, 0x09, 0x4B, 0x15, 0x00,
    0x25, 0x01, 0x75, 0x01, 0x95, 0x01, 0x91, 0x02, 0x75, 0x07, 0x95, 0x01, 0x91, 0x03, 0xC0,
    // dimmable lamp: report 3, 0..255
    0x85, 0x03, 0x06, 0x00, 0xFF, 0x09, 0x06, 0xA1, 0x00, 0x05, 0x08, 0x09, 0x4B, 0x15, 0x00,
    0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x01, 0x91, 0x02, 0xC0,
    // RGB lamp: report 4, red, green, blue in a Logical collection RGB LED
    0x85, 0x04, 0x06, 0x00, 0xFF, 0x09, 0x06, 0xA1, 0x00, 0x05, 0x08, 0x09, 0x52, 0xA1, 0x02,
    0x09, 0x53, 0x09, 0x55, 0x09, 0x54, 0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x03,
    0x91, 0x02, 0xC0, 0xC0,
    // capabilities
    0x85, 0x10, 0x06, 0x00, 0xFF, 0x09, 0x10, 0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95,
    0x3F, 0xB1, 0x02,
    // fast buttons
    0x85, 0x11, 0x09, 0x11, 0x75, 0x08, 0x95, 0x01, 0xB1, 0x02,
    // display and LED data
    0x85, 0x20, 0x09, 0x20, 0x75, 0x08, 0x95, 0x3F, 0x91, 0x02,
    // what the LEDs draw: 10 bytes, as anydeck's virtual device declares it
    0x85, 0x12, 0x09, 0x12, 0x75, 0x08, 0x95, 0x0A, 0x81, 0x02,
    0xC0,
};

int failures = 0;

void expect(bool ok, const char* what) {
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
  failures += ok ? 0 : 1;
}

}  // namespace

int main() {
  uint8_t out[anydeck::kMaxDescriptor];

  Layout keypad;
  keypad.keys = 6;
  keypad.encoders = 1;
  keypad.encoderHasButton[0] = true;
  keypad.display = true;
  const uint16_t length = anydeck::detail::buildDescriptor(keypad, out);
  expect(length == sizeof(kKeypad), "keypad: 120 bytes, as before");
  expect(length == sizeof(kKeypad) && memcmp(out, kKeypad, length) == 0, "keypad: the same bytes as before");
  if (length != sizeof(kKeypad) || memcmp(out, kKeypad, length) != 0) {
    for (uint16_t i = 0; i < length; ++i) {
      printf("%02X%s", out[i], i < sizeof(kKeypad) && out[i] == kKeypad[i] ? " " : "*");
    }
    printf("\n");
  }
  expect(keypad.inputLength() == 3, "keypad: report 0x01 is keys, click, turn");
  expect(keypad.encoderOffset(0) == 1, "keypad: the click is the second byte");
  expect(keypad.buttons() == 7 && keypad.fastButtonBytes() == 1, "keypad: 7 buttons, one byte of fast buttons");

  // LEDs: lamps as output reports, report 0x12 for the groups and matrices.
  Layout lamps;
  lamps.keys = 1;
  lamps.lamps = 3;
  lamps.lampKind[0] = anydeck::detail::LampKind::kOnOff;
  lamps.lampKind[1] = anydeck::detail::LampKind::kDimmable;
  lamps.lampKind[2] = anydeck::detail::LampKind::kRgb;
  lamps.display = true;  // LED groups take report 0x20
  lamps.ledPower = true;
  const uint16_t lampsLength = anydeck::detail::buildDescriptor(lamps, out);
  expect(lampsLength == sizeof(kLamps) && memcmp(out, kLamps, lampsLength) == 0,
         "LEDs: three lamps, RGB LED collection, input report 0x12");
  if (lampsLength != sizeof(kLamps) || memcmp(out, kLamps, lampsLength) != 0) {
    for (uint16_t i = 0; i < lampsLength; ++i) {
      printf("%02X%s", out[i], i < sizeof(kLamps) && out[i] == kLamps[i] ? " " : "*");
    }
    printf("\n");
  }
  expect(lamps.lampBytes(0) == 1 && lamps.lampBytes(1) == 1 && lamps.lampBytes(2) == 3,
         "LEDs: a byte per lamp, three for RGB");

  // The largest device the limits allow still fits its buffers and one report.
  Layout largest;
  largest.keys = anydeck::kMaxKeys;
  largest.encoders = anydeck::kMaxEncoders;
  for (bool& has : largest.encoderHasButton) has = true;
  largest.toggles = anydeck::kMaxToggles;
  largest.analogs = anydeck::kMaxAnalogs;
  for (uint8_t& usage : largest.analogUsage) usage = anydeck::detail::kUsageDial;
  largest.display = true;
  largest.lamps = anydeck::kMaxLamps;
  for (auto& kind : largest.lampKind) kind = anydeck::detail::LampKind::kRgb;
  largest.ledPower = true;
  const uint16_t largestLength = anydeck::detail::buildDescriptor(largest, out);
  expect(largestLength <= anydeck::kMaxDescriptor, "largest: descriptor fits its buffer");
  expect(largest.inputLength() <= 63, "largest: report 0x01 fits 63 bytes");
  expect(largest.fastButtonBytes() <= anydeck::kFastButtonBytes, "largest: fast buttons fit");
  printf("      largest: %u bytes of descriptor, %u of report 0x01\n", largestLength, largest.inputLength());

  // An encoder without a click is a dial alone; nine keys take two bytes.
  Layout other;
  other.keys = 9;
  other.encoders = 2;
  other.encoderHasButton[0] = false;
  other.encoderHasButton[1] = true;
  expect(other.encoderOffset(0) == 2 && other.encoderOffset(1) == 3, "nine keys, two encoders: offsets");
  expect(other.inputLength() == 5, "nine keys, two encoders: five bytes");
  expect(other.buttons() == 10 && other.fastButtonBytes() == 2, "nine keys, two encoders: ten buttons");

  // Toggle switches: two with two positions, three with three. The three-way
  // ones follow as one group, two bits each, values 0 to 2.
  Layout switches;
  switches.toggles = 2;
  switches.threeWays = 3;
  const uint16_t switchesLength = anydeck::detail::buildDescriptor(switches, out);
  const uint8_t kThreeWay[] = {0x06, 0x00, 0xFF, 0x09, 0x04, 0xA1, 0x00, 0x05, 0x09, 0x19, 0x03, 0x29, 0x05,
                               0x15, 0x00, 0x25, 0x02, 0x75, 0x02, 0x95, 0x03, 0x81, 0x22, 0x75, 0x02, 0x95,
                               0x01, 0x81, 0x03, 0xC0};
  bool found = false;
  for (uint16_t i = 0; i + sizeof(kThreeWay) <= switchesLength && !found; ++i) {
    found = memcmp(out + i, kThreeWay, sizeof(kThreeWay)) == 0;
  }
  expect(found, "switches: three-way group, buttons 3-5, logical 0-2, 2 bits each, no preferred state");
  expect(switches.togglesOffset() == 0 && switches.threeWaysOffset() == 1, "switches: two-way bits, then three-way");
  expect(switches.inputLength() == 2, "switches: two bytes");
  expect(switches.buttons() == 5, "switches: five buttons");

  // As many three-way switches as allowed, with everything else at its limit.
  Layout threeWays = largest;
  threeWays.toggles = 0;
  threeWays.threeWays = anydeck::kMaxToggles;
  const uint16_t threeWaysLength = anydeck::detail::buildDescriptor(threeWays, out);
  expect(threeWaysLength <= anydeck::kMaxDescriptor, "largest, three-way: descriptor fits its buffer");
  expect(threeWays.inputLength() <= 63, "largest, three-way: report 0x01 fits 63 bytes");

  return failures == 0 ? 0 : 1;
}
