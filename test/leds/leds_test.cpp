// Checks the LEDs' pieces on a PC, no board needed:
//
//   c++ -std=c++17 -I src test/leds/leds_test.cpp src/anydeck/Capabilities.cpp src/anydeck/LedBuffer.cpp src/anydeck/PaintedPicture.cpp src/anydeck/PowerBudget.cpp -o /tmp/leds_test && /tmp/leds_test
//
// The expected bytes come from anydeck's own side of the contract - its
// virtual device (backend/src/utils/hid/virtual) and its packet builders
// (utils/outputs/led_packets.py, display_packets.py, pixel_formats.py) - so
// both read the same.

#include <stdio.h>
#include <string.h>

#include <vector>

#include "anydeck/Capabilities.h"
#include "anydeck/LedBuffer.h"
#include "anydeck/MatrixMap.h"
#include "anydeck/PaintedPicture.h"
#include "anydeck/PowerBudget.h"

using namespace anydeck::detail;

namespace {

int failures = 0;

void expect(bool ok, const char* what) {
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
  failures += ok ? 0 : 1;
}

bool same(const uint8_t* got, uint16_t length, const std::vector<uint8_t>& wanted) {
  if (length == wanted.size() && memcmp(got, wanted.data(), length) == 0) {
    return true;
  }
  printf("      got   ");
  for (uint16_t i = 0; i < length; ++i) printf("%02x ", got[i]);
  printf("\n      wanted");
  for (uint8_t value : wanted) printf(" %02x", value);
  printf("\n");
  return false;
}

// A packet of report 0x20 without its id, padded to 63 bytes as it comes.
std::vector<uint8_t> packet(std::vector<uint8_t> body) {
  body.resize(63, 0);
  return body;
}

// --- capability entries -------------------------------------------------------------

void entries() {
  uint8_t out[32];

  // A ring of 12 RGB LEDs, LED 0 at the top, 33 mm across: the virtual
  // device's _led_group_entry.
  LedGroupEntry ring;
  ring.count = 12;
  ring.shape = kLedShapeRing;
  ring.sizeTenthMm = 330;
  expect(same(out, writeLedGroupEntry(ring, out),
              {0x0c, 0x00, 0x01, 0x01, 0x00, 0x0e, 0x01, 0x00, 0x4a, 0x01, 0x00, 0xff, 0xff}),
         "0x05: a ring of 12, as anydeck's virtual device says it");

  // 30 RGBW LEDs in a line from the right, group 1.
  LedGroupEntry strip;
  strip.count = 30;
  strip.colour = kLedColourRgbw;
  strip.index = 1;
  strip.startAngle = 0;
  strip.direction = 1;
  strip.sizeTenthMm = 4833;
  expect(same(out, writeLedGroupEntry(strip, out),
              {0x1e, 0x00, 0x03, 0x00, 0x01, 0x00, 0x00, 0x01, 0xe1, 0x12, 0x00, 0xff, 0xff}),
         "0x05: an RGBW strip from the right");

  // Four MAX7219 modules: 32 x 8, one bit, painted and dimmable, LED dots,
  // red.
  DisplayEntry matrix;
  matrix.width = 32;
  matrix.height = 8;
  matrix.pixelFormat = kPixelFormatOneBit;
  matrix.physicalWidthTenthMm = 1280;
  matrix.physicalHeightTenthMm = 320;
  matrix.flags = kFlagPainted | kFlagDimmable;
  matrix.shape = kShapeLedDots;
  matrix.light = rgb565(255, 0, 0);
  expect(same(out, writeDisplayEntry(matrix, out),
              {0x20, 0x00, 0x08, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x05, 0x40,
               0x01, 0x03, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0xf8}),
         "0x02: a MAX7219 32 x 8 matrix, all 22 bytes");

  // The keypad's display still says its 15 bytes.
  DisplayEntry keypad;
  keypad.width = 280;
  keypad.height = 240;
  keypad.rotation = 3;
  keypad.cornerRadius = 43;
  keypad.physicalWidthTenthMm = 326;
  keypad.physicalHeightTenthMm = 279;
  keypad.flags = kFlagPieces | kFlagPacks | kFlagKeeps | kFlagDimmable;
  keypad.keepKb = 1024;
  keypad.length = 15;
  expect(same(out, writeDisplayEntry(keypad, out),
              {0x18, 0x01, 0xf0, 0x00, 0x01, 0x00, 0x03, 0x2b, 0x46, 0x01, 0x17, 0x01, 0xe1, 0x00, 0x04}),
         "0x02: the keypad's display, 15 bytes as before");

  // An SSD1306 OLED, 128 x 64: one bit, painted and dimmable, white - the
  // bytes of anydeck's virtual 0.96" OLED.
  DisplayEntry oled;
  oled.width = 128;
  oled.height = 64;
  oled.pixelFormat = kPixelFormatOneBit;
  oled.physicalWidthTenthMm = 219;
  oled.physicalHeightTenthMm = 109;
  oled.flags = kFlagPainted | kFlagDimmable;
  oled.light = 0xFFFF;
  expect(same(out, writeDisplayEntry(oled, out),
              {0x80, 0x00, 0x40, 0x00, 0x02, 0x00, 0x00, 0x00, 0xdb, 0x00, 0x6d,
               0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff}),
         "0x02: an OLED, as anydeck's virtual one");

  // WeAct's 2.13" e-paper in landscape: one bit, painted, not dimmable; an
  // e-paper with partial refresh, 1.9 s full, 0.8 s partial.
  DisplayEntry paper;
  paper.width = 250;
  paper.height = 122;
  paper.pixelFormat = kPixelFormatOneBit;
  paper.rotation = 1;
  paper.physicalWidthTenthMm = 486;
  paper.physicalHeightTenthMm = 237;
  paper.flags = kFlagPainted;
  paper.refresh = kRefreshEPaper | kRefreshPartial;
  paper.fullTenths = 20;
  paper.partialTenths = 8;
  expect(same(out, writeDisplayEntry(paper, out),
              {0xfa, 0x00, 0x7a, 0x00, 0x02, 0x00, 0x01, 0x00, 0xe6, 0x01, 0xed,
               0x00, 0x02, 0x00, 0x00, 0x00, 0x03, 0x14, 0x08, 0x00, 0xff, 0xff}),
         "0x02: an e-paper says how it refreshes");
}

// --- pages ---------------------------------------------------------------------------

void pages() {
  uint8_t out[64];

  // The keypad: one page, as before.
  CapabilityList keypad;
  const uint8_t info[] = {kProtocolVersion, 1};
  keypad.add(kEntryDeviceInfo, info, 2);
  uint8_t display[22];
  DisplayEntry entry;
  entry.width = 280;
  entry.height = 240;
  entry.length = 15;
  keypad.add(kEntryDisplay, display, writeDisplayEntry(entry, display));
  const uint16_t length = keypad.page(0, out, 63);
  expect(keypad.pages() == 1 && length == 23 && out[21] == kEntryEnd && out[22] == 0,
         "pages: the keypad's list is one page of 23 bytes, ending in the end");
  expect(keypad.page(1, out, 63) == 0, "pages: no page 1 for the keypad");

  // A matrix and six rings: two pages, split where anydeck's
  // capability.split splits them.
  CapabilityList list;
  list.add(kEntryDeviceInfo, info, 2);
  DisplayEntry matrix;
  matrix.width = 32;
  matrix.height = 8;
  matrix.pixelFormat = kPixelFormatOneBit;
  matrix.physicalWidthTenthMm = 1280;
  matrix.physicalHeightTenthMm = 320;
  matrix.flags = kFlagPainted | kFlagDimmable;
  matrix.shape = kShapeLedDots;
  matrix.light = rgb565(255, 0, 0);
  list.add(kEntryDisplay, display, writeDisplayEntry(matrix, display));
  for (uint8_t i = 0; i < 6; ++i) {
    LedGroupEntry ring;
    ring.count = static_cast<uint16_t>(12 + i);
    ring.shape = kLedShapeRing;
    ring.index = i;
    uint8_t payload[kLedGroupEntryBytes];
    list.add(kEntryLedGroup, payload, writeLedGroupEntry(ring, payload));
  }
  expect(list.pages() == 2, "pages: a matrix and six rings take two pages");
  expect(same(out, list.page(0, out, 63),
              {0x01, 0x02, 0x01, 0x01, 0x02, 0x16, 0x20, 0x00, 0x08, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x05,
               0x40, 0x01, 0x03, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0xf8, 0x05, 0x0d, 0x0c, 0x00,
               0x01, 0x01, 0x00, 0x0e, 0x01, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0x05, 0x0d, 0x0d, 0x00, 0x01,
               0x01, 0x01, 0x0e, 0x01, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0x04, 0x01, 0x01}),
         "pages: page 0 ends with 'more, page 1'");
  expect(same(out, list.page(1, out, 63),
              {0x05, 0x0d, 0x0e, 0x00, 0x01, 0x01, 0x02, 0x0e, 0x01, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0x05,
               0x0d, 0x0f, 0x00, 0x01, 0x01, 0x03, 0x0e, 0x01, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0x05, 0x0d,
               0x10, 0x00, 0x01, 0x01, 0x04, 0x0e, 0x01, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0x05, 0x0d, 0x11,
               0x00, 0x01, 0x01, 0x05, 0x0e, 0x01, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0x00, 0x00}),
         "pages: page 1 has the rest and the end");
  expect(list.page(0, out, 40) == 0, "pages: no answer into too little room");
}

// --- LED packets into the buffer --------------------------------------------------

void buffer() {
  uint8_t pending[12 * 3], shown[12 * 3];
  LedBuffer group;
  group.begin(12, 3, pending, shown);

  // led_packets.colours(0, 2, [(1,2,3), (4,5,6)]) and fill(0, 3, 5, (9,8,7)).
  const auto colours = packet({0x10, 0x00, 0x02, 0x00, 0x02, 1, 2, 3, 4, 5, 6});
  const auto fill = packet({0x11, 0x00, 0x03, 0x00, 0x05, 0x00, 9, 8, 7});
  group.receive(colours.data(), 63);
  group.receive(fill.data(), 63);
  expect(shown[6] == 0 && shown[9] == 0, "buffer: nothing lit before 'show'");
  expect(group.show(), "buffer: 'show' changes what is lit");
  expect(shown[6] == 1 && shown[7] == 2 && shown[8] == 3, "buffer: LED 2 red, green, blue as sent");
  expect(shown[9] == 9 && shown[10] == 8 && shown[11] == 7, "buffer: LED 3 from the fill, which came after the colours");
  expect(shown[21] == 9 && shown[24] == 0, "buffer: the fill reaches LED 7 and stops");
  expect(!group.show(), "buffer: 'show' again without news changes nothing");

  // A fill past the end stops at the last LED.
  const auto past = packet({0x11, 0x00, 0x0a, 0x00, 0x10, 0x00, 1, 1, 1});
  group.receive(past.data(), 63);
  group.show();
  expect(shown[33] == 1 && shown[35] == 1, "buffer: a fill past the end lights up to the last LED");

  expect(group.dark() && shown[6] == 0 && pending[6] == 0, "buffer: 'own screen' is dark at once");
  group.show();
  expect(shown[9] == 0, "buffer: and what came before it does not come back");

  // 20 mA a colour at 255: LED 2 (1+2+3) and white at full.
  const uint8_t white[] = {255, 255, 255, 255, 255, 255};
  expect(LedBuffer::milliamps(white, 6) == 120, "estimate: two white LEDs draw 120 mA");
  uint8_t ring[12 * 3];
  memset(ring, 255, sizeof(ring));
  expect(LedBuffer::milliamps(ring, sizeof(ring)) == 720, "estimate: a white ring of 12 draws 720 mA");
}

// --- a painted matrix --------------------------------------------------------------

void painted() {
  // anydeck's paint of a 32 x 8 one-bit picture: a diagonal at the left and a
  // block from x 16 to 27, y 2 to 5 (pixel_formats.data, display_packets.paint).
  const std::vector<uint8_t> data = {0x00, 0x80, 0x81, 0x00, 0x00, 0x40, 0x81, 0x00, 0x10, 0x20, 0x00,
                                     0xff, 0xf0, 0x10, 0x00, 0xff, 0xf0, 0x08, 0x00, 0xff, 0xf0, 0x04,
                                     0x00, 0xff, 0xf0, 0x02, 0x81, 0x00, 0x00, 0x01, 0x81, 0x00};
  const uint32_t bytes = PaintedPicture::frameBytes(32, 8, kPixelFormatOneBit);
  std::vector<uint8_t> pending(bytes), shown(bytes), staging(bytes);
  PaintedPicture picture;
  picture.begin(32, 8, kPixelFormatOneBit, pending.data(), shown.data(), staging.data());
  expect(bytes == 32, "paint: 32 x 8 one bit is 32 bytes");

  const auto paint = packet({0x0d, 0x01, 0, 0, 0, 0, 32, 0, 8, 0, static_cast<uint8_t>(data.size()), 0, 0, 0});
  std::vector<uint8_t> body = {0x02, 0x00, 0x00};
  body.insert(body.end(), data.begin(), data.end());
  const auto first = packet(body);
  picture.receive(paint.data(), 63);
  picture.receive(first.data(), 63);
  expect(!PaintedPicture::lit(shown.data(), 32, 0, 0), "paint: nothing before 'show'");
  expect(picture.show(), "paint: 'show' brings the picture");
  bool diagonal = true;
  for (uint16_t i = 0; i < 8; ++i) {
    diagonal = diagonal && PaintedPicture::lit(shown.data(), 32, i, i) && !PaintedPicture::lit(shown.data(), 32, i + 1, i);
  }
  expect(diagonal, "paint: the diagonal, one dot a row");
  expect(PaintedPicture::lit(shown.data(), 32, 16, 2) && PaintedPicture::lit(shown.data(), 32, 27, 5) &&
             !PaintedPicture::lit(shown.data(), 32, 28, 5) && !PaintedPicture::lit(shown.data(), 32, 16, 6),
         "paint: the block, from x 16 to 27 and y 2 to 5");

  // A rectangle off whole bytes: x 3, 5 wide, row 0 - anydeck's data 00 f8.
  const auto narrow = packet({0x0d, 0x01, 3, 0, 0, 0, 5, 0, 1, 0, 2, 0, 0, 0});
  const auto narrowData = packet({0x02, 0x00, 0x00, 0x00, 0xf8});
  picture.receive(narrow.data(), 63);
  picture.receive(narrowData.data(), 63);
  picture.show();
  expect(PaintedPicture::lit(shown.data(), 32, 0, 0) && !PaintedPicture::lit(shown.data(), 32, 2, 0) &&
             PaintedPicture::lit(shown.data(), 32, 3, 0) && PaintedPicture::lit(shown.data(), 32, 7, 0) &&
             !PaintedPicture::lit(shown.data(), 32, 8, 0),
         "paint: x 3 to 7 lit in row 0, the dot at x 0 kept");

  // A packet missing: the rectangle is not taken.
  const auto block = packet({0x0d, 0x01, 0, 0, 0, 0, 32, 0, 8, 0, 70, 0, 0, 0});
  const auto skipped = packet({0x02, 0x01, 0x00, 0x87, 0xff});
  picture.receive(block.data(), 63);
  picture.receive(skipped.data(), 63);
  expect(!picture.show() && picture.dropped() == 1, "paint: a missing packet drops the rectangle");

  // A rectangle beyond the display is refused.
  const auto beyond = packet({0x0d, 0x01, 30, 0, 0, 0, 8, 0, 1, 0, 2, 0, 0, 0});
  const auto beyondData = packet({0x02, 0x00, 0x00, 0x00, 0xff});
  picture.receive(beyond.data(), 63);
  picture.receive(beyondData.data(), 63);
  expect(!picture.show(), "paint: a rectangle reaching past the display is refused");

  // "Clear" makes it dark on the next "show".
  const auto clear = packet({0x06, 0x01});
  picture.receive(clear.data(), 63);
  picture.show();
  expect(!PaintedPicture::lit(shown.data(), 32, 0, 0) && !PaintedPicture::lit(shown.data(), 32, 20, 3),
         "paint: 'clear' darkens it");

  // RGB565: 4 x 2 at (2, 1) on 8 x 4, PackBits on whole pixels across rows.
  const uint32_t colourBytes = PaintedPicture::frameBytes(8, 4, kPixelFormatRgb565);
  std::vector<uint8_t> p2(colourBytes), s2(colourBytes), t2(colourBytes);
  PaintedPicture colour;
  colour.begin(8, 4, kPixelFormatRgb565, p2.data(), s2.data(), t2.data());
  const auto rect = packet({0x0d, 0x00, 2, 0, 1, 0, 4, 0, 2, 0, 14, 0, 0, 0});
  const auto rectData =
      packet({0x02, 0x00, 0x00, 0x81, 0x00, 0xf8, 0x00, 0xe0, 0x07, 0x80, 0x1f, 0x00, 0x01, 0xa3, 0x08, 0xff, 0xff});
  colour.receive(rect.data(), 63);
  colour.receive(rectData.data(), 63);
  colour.show();
  expect(PaintedPicture::colour(s2.data(), 8, 2, 1) == 0xF800 && PaintedPicture::colour(s2.data(), 8, 4, 1) == 0xF800 &&
             PaintedPicture::colour(s2.data(), 8, 5, 1) == 0x07E0 && PaintedPicture::colour(s2.data(), 8, 2, 2) == 0x001F &&
             PaintedPicture::colour(s2.data(), 8, 4, 2) == 0x08A3 && PaintedPicture::colour(s2.data(), 8, 5, 2) == 0xFFFF &&
             PaintedPicture::colour(s2.data(), 8, 1, 1) == 0 && PaintedPicture::colour(s2.data(), 8, 6, 2) == 0,
         "paint: RGB565, runs across rows, nothing outside the rectangle");
}

// --- power ---------------------------------------------------------------------------

uint16_t word(const uint8_t* at) { return static_cast<uint16_t>(at[0] | (at[1] << 8)); }

void power() {
  PowerBudget budget;
  budget.begin(400);  // USB's 500 mA less 100 for the rest
  uint8_t report[10];
  uint32_t now = 0;
  // Each estimate long after the last: the highest of before no longer counts.
  auto later = [&]() { return now += 3 * kPeakMs; };

  budget.setEstimate(300, later());
  budget.write(report);
  expect(report[0] == 255 && report[1] == 0 && word(report + 2) == 300 && word(report + 4) == 400 &&
             word(report + 6) == 400 && word(report + 8) == 0,
         "power: 300 mA under 400: not dimmed, nothing to say");

  // A white ring of 12: 720 mA, dimmed to what 400 allows.
  budget.setEstimate(720, later());
  budget.write(report);
  expect(report[0] == 141 && report[1] == kReasonEstimated && word(report + 2) == 720,
         "power: 720 mA under 400 dims to 141 of 255, estimated");
  uint8_t ring[12 * 3];
  memset(ring, 255, sizeof(ring));
  for (uint8_t& value : ring) value = PowerBudget::dim(value, report[0]);
  expect(LedBuffer::milliamps(ring, sizeof(ring)) <= 400, "power: dimmed, the ring keeps within 400 mA");
  expect(LedBuffer::milliamps(ring, sizeof(ring)) >= 395, "power: and dims no more than needed");

  budget.setLimit(1000);
  budget.write(report);
  expect(report[0] == 255 && report[1] == 0 && word(report + 4) == 1000 && word(report + 6) == 400,
         "power: anydeck raises the limit to 1000: not dimmed, its own still 400");
  budget.setOwn(350);
  expect(budget.limit() == 1000 && budget.own() == 350, "power: a display brighter: the own share sinks, anydeck's limit stays");
  budget.setLimit(0);
  budget.setEstimate(5000, later());
  budget.write(report);
  expect(report[0] == 255 && word(report + 4) == 0, "power: limit 0 is none");
  budget.setLimit(kOwnLimit);
  budget.write(report);
  expect(word(report + 4) == 350 && report[0] == PowerBudget::levelFor(5000, 350), "power: 0xFFFF is the device's own again");
  budget.setOwn(400);
  expect(budget.limit() == 400, "power: the own limit follows the own share");

  // An effect breathing from 100 to 600 mA: dimmed by its brightest, evenly.
  budget.setEstimate(100, later());
  budget.setEstimate(600, now += 200);
  const uint8_t top = budget.level();
  budget.setEstimate(100, now += 300);
  expect(top == PowerBudget::levelFor(600, 400) && budget.level() == top && budget.needed() == 600,
         "power: an effect's low moment keeps the dimming of its brightest");
  budget.setEstimate(100, now += kPeakMs);
  expect(budget.level() == top, "power: a period later the brightest still counts");
  budget.setEstimate(100, now += kPeakMs);
  expect(budget.level() == 255 && budget.needed() == 100, "power: two periods without it: forgotten");

  // The voltage sinks below 4.5 V: down an eighth each measurement, from
  // where it is, until it recovers.
  budget.setEstimate(200, later());
  budget.measure(-1, 4300, 4500);
  budget.write(report);
  expect(report[0] == 224 && report[1] == kReasonVoltage && word(report + 8) == 4300,
         "power: the voltage drops: dimmed an eighth, says why and the voltage");
  budget.measure(-1, 4300, 4500);
  expect(budget.level() == 196, "power: still low: another eighth");
  budget.measure(-1, 4580, 4500);
  expect(budget.level() == 196, "power: just above the mark: stays");
  for (int i = 0; i < 10; ++i) budget.measure(-1, 4900, 4500);
  expect(budget.level() == 255 && budget.reasons() == 0, "power: well above: back to full, slowly");

  // An INA219 measures more than the limit.
  budget.measure(450, 0, 4500);
  expect(budget.level() == 224 && (budget.reasons() & kReasonMeasured), "power: measured 450 mA over 400: dimmed");
  expect(budget.needed() == 450 * 255 / 224, "power: what it needs, measured, scaled back up");

  budget.setBrownout(true);
  budget.write(report);
  expect(report[1] & kReasonBrownout, "power: the brownout is said");

  {
    // anydeck's fixed level: the estimate counts after it, so a setting
    // dimmed to fit is not dimmed again.
    PowerBudget fixed;
    fixed.begin(200);
    fixed.setFixed(31);
    fixed.setEstimate(1567, 0);
    expect(fixed.level() == 31 && !(fixed.reasons() & kReasonEstimated) && fixed.needed() == 1567,
           "power: fixed level holds while what is left fits");
    fixed.setFixed(64);
    expect(fixed.level() == 64 * PowerBudget::levelFor(1567 * 64 / 255, 200) / 255 &&
               (fixed.reasons() & kReasonEstimated),
           "power: fixed level too high: the device dims further");
  }

  expect(PowerBudget::levelFor(800, 400) == 127 && PowerBudget::levelFor(400, 400) == 255 &&
             PowerBudget::levelFor(9999, 0) == 255,
         "power: levelFor - half, exactly the limit, no limit");

  // What the rest of the device takes.
  expect(displayMilliampsAtFull(240 * 280) == 44 && displayMilliampsAtFull(128 * 64) == 15 &&
             displayMilliampsAtFull(480 * 320) == 87,
         "power: a display's estimate grows with its pixels");
  expect(displayMilliamps(44, 255, true) == 44 && displayMilliamps(44, 128, true) == 23 &&
             displayMilliamps(44, 128, false) == 44 && displayMilliamps(44, 0, true) == 0,
         "power: a display at its brightness; one that cannot dim draws all; off draws none");
  expect(max7219Milliamps(64, 15) == 310 && max7219Milliamps(64, 0) == 10 && max7219Milliamps(0, 15) == 0,
         "power: a MAX7219 module all lit, at full and at the lowest step");
  expect(ledShare(500, 80 + 44) == 376 && ledShare(500, 3 * 44 + 80) == 288 && ledShare(100, 200) == 0,
         "power: USB less the board and one display, less three, and nothing left");
}

// --- where pixels sit --------------------------------------------------------------

void maps() {
  // An 8 x 8 matrix wired in rows that snake, from the top left.
  MatrixWiring snake;
  expect(ledIndex(snake, 0, 0) == 0 && ledIndex(snake, 7, 0) == 7 && ledIndex(snake, 7, 1) == 8 &&
             ledIndex(snake, 0, 1) == 15 && ledIndex(snake, 0, 2) == 16,
         "wiring: rows that snake");
  MatrixWiring straight;
  straight.serpentine = false;
  expect(ledIndex(straight, 0, 1) == 8 && ledIndex(straight, 7, 1) == 15, "wiring: rows that do not");
  // 32 x 8 wired down columns that snake, from the top left - the usual
  // flexible panel.
  MatrixWiring columns;
  columns.width = 32;
  columns.columns = true;
  expect(ledIndex(columns, 0, 7) == 7 && ledIndex(columns, 1, 7) == 8 && ledIndex(columns, 1, 0) == 15,
         "wiring: columns that snake");
  MatrixWiring corner;
  corner.startRight = true;
  corner.startBottom = true;
  expect(ledIndex(corner, 7, 7) == 0 && ledIndex(corner, 0, 7) == 7 && ledIndex(corner, 0, 6) == 8,
         "wiring: from the bottom right");

  // Turning: 8 wide and 32 high on a 32 x 8 chain.
  const Point a = rotate(0, 0, 1, 32, 8);
  const Point b = rotate(7, 31, 1, 32, 8);
  expect(a.x == 0 && a.y == 7 && b.x == 31 && b.y == 0, "rotate: a quarter turn");
  const Point c = rotate(0, 0, 2, 32, 8);
  expect(c.x == 31 && c.y == 7, "rotate: half a turn");

  // FC-16, input on the right: the top left dot is in the last module, digit
  // 0, highest bit; the top right one in module 0, lowest bit.
  const Max7219Wiring fc16;
  const Max7219Dot topLeft = max7219Dot(fc16, 4, true, 0, 0);
  const Max7219Dot topRight = max7219Dot(fc16, 4, true, 31, 0);
  const Max7219Dot bottom = max7219Dot(fc16, 4, true, 8, 7);
  expect(topLeft.module == 3 && topLeft.digit == 0 && topLeft.bit == 7, "max7219: FC-16 top left");
  expect(topRight.module == 0 && topRight.digit == 0 && topRight.bit == 0, "max7219: FC-16 top right");
  expect(bottom.module == 2 && bottom.digit == 7 && bottom.bit == 7, "max7219: FC-16 bottom row");
  const Max7219Wiring generic{false, true, true};
  const Max7219Dot g = max7219Dot(generic, 1, true, 2, 0);
  expect(g.digit == 2 && g.bit == 7, "max7219: digits as columns");
}

}  // namespace

int main() {
  entries();
  pages();
  buffer();
  painted();
  power();
  maps();
  return failures == 0 ? 0 : 1;
}
