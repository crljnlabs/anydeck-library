#include "Layout.h"

namespace anydeck {
namespace detail {

namespace {

uint8_t bytesFor(uint8_t bits) { return static_cast<uint8_t>((bits + 7) / 8); }

// Appends items to the descriptor. A descriptor is a sequence of items; most
// only set a value the reader keeps ("usage page", "report size"), and only
// Input, Output and Feature turn what was set so far into fields.
class Writer {
 public:
  explicit Writer(uint8_t* out) : out_(out) {}

  void bytes(uint8_t a) { out_[at_++] = a; }
  void bytes(uint8_t a, uint8_t b) {
    bytes(a);
    bytes(b);
  }
  void bytes(uint8_t a, uint8_t b, uint8_t c) {
    bytes(a, b);
    bytes(c);
  }

  void vendorPage() { bytes(0x06, 0x00, 0xFF); }  // Usage Page (Vendor Defined 0xFF00)
  void buttonPage() { bytes(0x05, 0x09); }        // Usage Page (Button)
  void desktopPage() { bytes(0x05, 0x01); }       // Usage Page (Generic Desktop)
  void usage(uint8_t usage) { bytes(0x09, usage); }
  void reportId(uint8_t id) { bytes(0x85, id); }
  void physical() { bytes(0xA1, 0x00); }
  void end() { bytes(0xC0); }
  void logical(uint8_t min, uint8_t max) {
    bytes(0x15, min);
    bytes(0x25, max);
  }
  void size(uint8_t bits, uint8_t count) {
    bytes(0x75, bits);
    bytes(0x95, count);
  }
  void input(uint8_t flags) { bytes(0x81, flags); }
  void output(uint8_t flags) { bytes(0x91, flags); }
  void ledPage() { bytes(0x05, 0x08); }  // Usage Page (LED)

  // Constant bits that fill the byte up.
  void padTo8(uint8_t usedBits) {
    const uint8_t rest = static_cast<uint8_t>((8 - usedBits % 8) % 8);
    if (rest == 0) {
      return;
    }
    size(rest, 1);
    input(kConstant);
  }

  // A group of buttons, one bit each, in a physical collection of its own.
  void buttons(uint8_t groupUsage, uint8_t first, uint8_t count, uint8_t flags) {
    vendorPage();
    usage(groupUsage);
    physical();
    buttonPage();
    bytes(0x19, first);                               // Usage Minimum
    bytes(0x29, static_cast<uint8_t>(first + count - 1));  // Usage Maximum
    logical(0, 1);
    size(1, count);
    input(flags);
    padTo8(count);
    end();
  }

  uint16_t length() const { return at_; }

  static constexpr uint8_t kVariable = 0x02;   // Data, Variable, Absolute
  static constexpr uint8_t kConstant = 0x03;   // Constant - padding
  static constexpr uint8_t kRelative = 0x06;   // Data, Variable, Relative
  static constexpr uint8_t kNoPreferred = 0x22;  // Data, Variable, Absolute, No Preferred State

 private:
  uint8_t* out_;
  uint16_t at_ = 0;
};

// Vendor usages that name the groups. Every collection is vendor defined:
// macOS publishes one DeviceUsagePair per application *and* physical
// collection, and its keyboard driver matches on the Generic Desktop usages
// Keyboard, Keypad, Multi-axis and System Control. A group named "Keypad" was
// enough for macOS to take the keys and turn them into clicks in the focused
// window, although the application collection around it was vendor defined.
//
// The items *within* the groups do use standard usages - buttons on the button
// page, an encoder as a dial - because they are no matching surface on macOS,
// and because they let anydeck, and any software that has never heard of the
// device, tell the parts apart.
//
// What Linux makes of it has not been tried on a Linux machine yet. Reading
// the kernel's hid-input, it looks for at least one collection with an input
// usage (mouse, keyboard, joystick, ...) before it creates an input device at
// all, and finds none here - but that is a reading, not a test. The test is in
// anydeck's docs/testing.md.
constexpr uint8_t kGroupApplication = 0x01;
constexpr uint8_t kGroupKeys = 0x02;
constexpr uint8_t kGroupEncoder = 0x03;
constexpr uint8_t kGroupToggles = 0x04;
constexpr uint8_t kGroupAnalog = 0x05;
constexpr uint8_t kGroupLamp = 0x06;

// LED page usages (HID Usage Tables, LED page 0x08).
constexpr uint8_t kUsageGenericIndicator = 0x4B;
constexpr uint8_t kUsageRgbLed = 0x52;
constexpr uint8_t kUsageRedChannel = 0x53;
constexpr uint8_t kUsageBlueChannel = 0x54;
constexpr uint8_t kUsageGreenChannel = 0x55;

}  // namespace

uint8_t Layout::encoderButtons() const {
  uint8_t count = 0;
  for (uint8_t i = 0; i < encoders; ++i) {
    count += encoderHasButton[i] ? 1 : 0;
  }
  return count;
}

uint8_t Layout::buttons() const { return static_cast<uint8_t>(keys + encoderButtons() + toggles + threeWays); }

uint8_t Layout::encoderOffset(uint8_t encoder) const {
  uint8_t at = bytesFor(keys);
  for (uint8_t i = 0; i < encoder; ++i) {
    at += encoderHasButton[i] ? 2 : 1;
  }
  return at;
}

uint8_t Layout::togglesOffset() const { return encoderOffset(encoders); }

uint8_t Layout::threeWaysOffset() const { return static_cast<uint8_t>(togglesOffset() + bytesFor(toggles)); }

uint8_t Layout::analogOffset(uint8_t analog) const {
  return static_cast<uint8_t>(threeWaysOffset() + bytesFor(static_cast<uint8_t>(2 * threeWays)) + analog);
}

uint8_t Layout::inputLength() const { return analogOffset(analogs); }

uint16_t buildDescriptor(const Layout& layout, uint8_t* out) {
  Writer w(out);

  w.vendorPage();
  w.usage(kGroupApplication);
  w.bytes(0xA1, 0x01);  // Collection (Application)

  const bool hasInput = layout.inputLength() > 0;
  if (hasInput) {
    w.reportId(kReportInput);
  }

  // --- the keys: one group, a button each -----------------------------------
  uint8_t button = 1;
  if (layout.keys > 0) {
    w.buttons(kGroupKeys, button, layout.keys, Writer::kVariable);
    button += layout.keys;
  }

  // --- the encoders: dial and click are one part ----------------------------
  // The dial turns relative, signed: what was turned since the last report.
  for (uint8_t i = 0; i < layout.encoders; ++i) {
    w.vendorPage();
    w.usage(kGroupEncoder);
    w.physical();
    if (layout.encoderHasButton[i]) {
      w.buttonPage();
      w.usage(button++);
      w.logical(0, 1);
      w.size(1, 1);
      w.input(Writer::kVariable);
      w.padTo8(1);
    }
    w.desktopPage();
    w.usage(kUsageDial);
    w.logical(0x81, 0x7F);  // -127 to 127
    w.size(8, 1);
    w.input(Writer::kRelative);
    w.end();
  }

  // --- toggle switches: buttons that stay where they were put ---------------
  if (layout.toggles > 0) {
    w.buttons(kGroupToggles, button, layout.toggles, Writer::kNoPreferred);
    button += layout.toggles;
  }

  // --- three-position switches: one button each with the values 0 to 2 ------
  // 0 one side, 1 the middle, 2 the other side. Still the Button page with no
  // preferred state - a switch - but two bits wide: anydeck reads the number
  // of positions off the logical range.
  if (layout.threeWays > 0) {
    w.vendorPage();
    w.usage(kGroupToggles);
    w.physical();
    w.buttonPage();
    w.bytes(0x19, button);                                                // Usage Minimum
    w.bytes(0x29, static_cast<uint8_t>(button + layout.threeWays - 1));  // Usage Maximum
    w.logical(0, 2);
    w.size(2, layout.threeWays);
    w.input(Writer::kNoPreferred);
    w.padTo8(static_cast<uint8_t>(2 * layout.threeWays));
    w.end();
    button += layout.threeWays;
  }

  // --- potentiometers and faders: absolute, 0 to 255 ------------------------
  for (uint8_t i = 0; i < layout.analogs; ++i) {
    w.vendorPage();
    w.usage(kGroupAnalog);
    w.physical();
    w.desktopPage();
    w.usage(layout.analogUsage[i]);
    w.bytes(0x15, 0x00);        // Logical Minimum (0)
    w.bytes(0x26, 0xFF, 0x00);  // Logical Maximum (255)
    w.size(8, 1);
    w.input(Writer::kVariable);
    w.end();
  }

  // --- lamps: an output report each, written by the PC ----------------------
  // A lamp in a report of its own: writing it changes no other lamp. An RGB
  // lamp is red, green and blue in a Logical collection named RGB LED, which
  // is how anydeck knows the three channels for one lamp.
  for (uint8_t i = 0; i < layout.lamps; ++i) {
    w.reportId(static_cast<uint8_t>(kReportFirstLamp + i));
    w.vendorPage();
    w.usage(kGroupLamp);
    w.physical();
    w.ledPage();
    switch (layout.lampKind[i]) {
      case LampKind::kOnOff:
        w.usage(kUsageGenericIndicator);
        w.logical(0, 1);
        w.size(1, 1);
        w.output(Writer::kVariable);
        w.size(7, 1);
        w.output(Writer::kConstant);
        break;
      case LampKind::kDimmable:
        w.usage(kUsageGenericIndicator);
        w.bytes(0x15, 0x00);        // Logical Minimum (0)
        w.bytes(0x26, 0xFF, 0x00);  // Logical Maximum (255)
        w.size(8, 1);
        w.output(Writer::kVariable);
        break;
      case LampKind::kRgb:
        w.usage(kUsageRgbLed);
        w.bytes(0xA1, 0x02);  // Collection (Logical)
        w.usage(kUsageRedChannel);
        w.usage(kUsageGreenChannel);
        w.usage(kUsageBlueChannel);
        w.bytes(0x15, 0x00);        // Logical Minimum (0)
        w.bytes(0x26, 0xFF, 0x00);  // Logical Maximum (255)
        w.size(8, 3);
        w.output(Writer::kVariable);
        w.end();
        break;
    }
    w.end();
  }

  // --- what the descriptor cannot express: the capability report ------------
  w.reportId(kReportCapabilities);
  w.vendorPage();
  w.usage(kReportCapabilities);
  w.bytes(0x15, 0x00);        // Logical Minimum (0)
  w.bytes(0x26, 0xFF, 0x00);  // Logical Maximum (255)
  w.size(8, 63);
  w.bytes(0xB1, 0x02);  // Feature (Data, Variable, Absolute)

  // --- which buttons report at once: read and written by the PC -------------
  // A bit per button, bit n for button n + 1; the value range is the one set
  // for the capability report above.
  if (layout.buttons() > 0) {
    w.reportId(kReportFastButtons);
    w.usage(kReportFastButtons);
    w.size(8, layout.fastButtonBytes());
    w.bytes(0xB1, 0x02);  // Feature (Data, Variable, Absolute)
  }

  // --- display data, PC to device -------------------------------------------
  if (layout.display) {
    w.reportId(kReportDisplay);
    w.usage(kReportDisplay);
    w.size(8, 63);
    w.bytes(0x91, 0x02);  // Output (Data, Variable, Absolute)
  }

  // --- what the LEDs draw, device to PC (input report 0x12) -----------------
  // Vendor page and the value range as set for the capability report: anydeck
  // reads it as the device's, not as an element.
  if (layout.ledPower) {
    w.reportId(kReportPower);
    w.usage(kReportPower);
    w.size(8, kPowerReportBytes);
    w.input(Writer::kVariable);
  }

  w.end();
  return w.length();
}

}  // namespace detail
}  // namespace anydeck
