// Checks how the parts' places reach the PC, no board needed:
//
//   c++ -std=c++17 -I src test/places/places_test.cpp src/anydeck/Places.cpp src/anydeck/Capabilities.cpp src/anydeck/Layout.cpp -o /tmp/places_test && /tmp/places_test
//
// With "bytes" as its argument it prints a device with a part of every kind,
// as two lines of hex: the report descriptor, then the capability list. What
// anydeck makes of those is checked on its side (backend/tests/test_places.py,
// LIBRARY_DESCRIPTOR and LIBRARY_CAPABILITIES).

#include <stdio.h>
#include <string.h>

#include <vector>

#include "anydeck/Places.h"

using namespace anydeck;
using namespace anydeck::detail;

namespace {

int failures = 0;

void expect(bool ok, const char* what) {
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
  failures += ok ? 0 : 1;
}

struct Part : Placeable<Part> {};

const Place* at(uint8_t column, uint8_t row, const PlaceOptions& options = {}) {
  // Kept for the run of the test, as the parts of a sketch are.
  return &(new Part)->at(column, row, options).place();
}

// The list as the PC puts it together: page after page, without the "more".
std::vector<uint8_t> read(const CapabilityList& list, uint8_t* pages = nullptr) {
  std::vector<uint8_t> all;
  for (uint8_t number = 0;; ++number) {
    uint8_t page[kPageBytes];
    const uint16_t length = list.page(number, page, sizeof(page));
    if (length < 2) {
      expect(false, "a page that was announced is there");
      return all;
    }
    const bool more = length >= 3 && page[length - 3] == kEntryMore && page[length - 2] == 1;
    all.insert(all.end(), page, page + length - (more ? 3 : 2));
    if (!more) {
      if (pages != nullptr) *pages = static_cast<uint8_t>(number + 1);
      return all;
    }
  }
}

bool same(const std::vector<uint8_t>& got, const std::vector<uint8_t>& wanted) {
  if (got == wanted) return true;
  printf("      got   ");
  for (uint8_t value : got) printf(" %02x", value);
  printf("\n      wanted");
  for (uint8_t value : wanted) printf(" %02x", value);
  printf("\n");
  return false;
}

// Six keys, an encoder with a click and a display: the crljn keypad.
void keypad() {
  Layout layout;
  layout.keys = 6;
  layout.encoders = 1;
  layout.encoderHasButton[0] = true;
  layout.display = true;
  PartPlaces places;
  for (uint8_t i = 0; i < 6; ++i) {
    places.keys[i] = at(static_cast<uint8_t>(i % 3 * 6), static_cast<uint8_t>(9 + i / 3 * 6));
  }
  places.encoders[0] = at(0, 1);
  places.displays[0] = at(8, 0);

  CapabilityList list;
  expect(addPlaces(list, layout, places, 1) == 0, "keypad: every place fits");
  expect(same(read(list),
              {0x07, 27, 0x01, 0x09, 4, 1, 0, 9, 0, 2, 6, 9, 0, 3, 12, 9, 0, 4, 0, 15, 0, 5, 6, 15, 0, 6, 12, 15, 0,
               0x07, 7, 0x01, 0x01, 4, 0x37, 0, 1, 0,
               0x07, 7, 0x00, 0x02, 4, 0, 8, 0, 0}),
         "keypad: keys by number, the encoder by its dial, the display by its position");
}

void nothingSaid() {
  Layout layout;
  layout.keys = 2;
  Part key;
  PartPlaces places;
  places.keys[0] = &key.place();
  CapabilityList list;
  expect(addPlaces(list, layout, places, 0) == 0 && read(list).empty(), "parts without a place: nothing is sent");
}

void turned() {
  Layout layout;
  layout.analogs = 2;
  layout.analogUsage[0] = kUsageSlider;
  layout.analogUsage[1] = kUsageSlider;
  PartPlaces places;
  places.analogs[0] = at(0, 0, {.width = 2, .height = 10});
  places.analogs[1] = at(4, 0, {.turns = 3});
  places.displays[0] = at(8, 0, {.width = 8, .height = 9, .turns = 5});
  CapabilityList list;
  addPlaces(list, layout, places, 1);
  expect(same(read(list),
              {0x07, 7, 0x01, 0x01, 4, 0x36, 4, 0, 3 | 1 << 2,
               0x07, 9, 0x01, 0x01, 6, 0x36, 0, 0, 0, 2, 10,
               0x07, 9, 0x00, 0x02, 6, 0, 8, 0, 1, 8, 9}),
         "turned and sized: the second fader is #1, five quarter turns are one");
}

// One part of every kind, two where the counting matters.
void everything(Layout& layout, PartPlaces& places) {
  layout.keys = 2;
  layout.encoders = 2;
  layout.encoderHasButton[1] = true;
  layout.toggles = 1;
  layout.threeWays = 1;
  layout.analogs = 3;
  layout.analogUsage[0] = kUsageSlider;
  layout.analogUsage[1] = kUsageDial;
  layout.analogUsage[2] = kUsageSlider;
  layout.display = true;
  layout.lamps = 3;
  layout.lampKind[0] = LampKind::kOnOff;
  layout.lampKind[1] = LampKind::kRgb;
  layout.lampKind[2] = LampKind::kDimmable;
  layout.ledPower = true;
  places.keys[0] = at(0, 0);
  places.keys[1] = at(4, 0, {.width = 8, .height = 4});
  places.encoders[0] = at(0, 5);
  places.encoders[1] = at(6, 5);
  places.toggles[0] = at(12, 5);
  places.threeWays[0] = at(16, 5, {.turns = 1});
  places.analogs[0] = at(20, 0, {.turns = 3});
  places.analogs[1] = at(23, 0);
  places.analogs[2] = at(30, 0, {.width = 2, .height = 16});
  places.lamps[0] = at(0, 12);
  places.lamps[1] = at(2, 12);
  places.lamps[2] = at(4, 12);
  places.displays[0] = at(0, 14, {.turns = 2});
  places.displays[1] = at(10, 14, {.width = 5, .height = 9, .turns = 1});
  places.matrices[0] = at(18, 18);
  places.groups[0] = at(26, 18);
}

std::vector<uint8_t> describe(const Layout& layout, const PartPlaces& places, uint8_t* leftOut, uint8_t* pages) {
  CapabilityList list;
  const uint8_t info[] = {kProtocolVersion, 3};
  list.add(kEntryDeviceInfo, info, sizeof(info));
  uint8_t payload[32];
  for (uint8_t i = 0; i < 3; ++i) {
    DisplayEntry entry;
    entry.width = 128;
    entry.height = 64;
    entry.index = i;
    list.add(kEntryDisplay, payload, writeDisplayEntry(entry, payload));
  }
  LedGroupEntry ring;
  ring.count = 12;
  ring.shape = kLedShapeRing;
  list.add(kEntryLedGroup, payload, writeLedGroupEntry(ring, payload));
  *leftOut = addPlaces(list, layout, places, 2);
  return read(list, pages);
}

// As much as one device takes, every part with a place and a size: the PC
// reads sixteen pages, and what does not fit is counted, never cut.
void full() {
  Layout layout;
  PartPlaces places;
  const Place* place = at(200, 200, {.width = 4, .height = 4});
  layout.keys = kMaxKeys;
  layout.encoders = kMaxEncoders;
  layout.toggles = kMaxToggles;
  layout.analogs = kMaxAnalogs;
  layout.lamps = kMaxLamps;
  for (auto& one : places.keys) one = place;
  for (auto& one : places.encoders) one = place;
  for (auto& one : places.toggles) one = place;
  for (auto& one : places.analogs) one = place;
  for (auto& one : places.lamps) one = place;
  for (auto& one : places.displays) one = place;
  for (auto& one : places.matrices) one = place;
  for (auto& one : places.groups) one = place;

  CapabilityList list;
  uint8_t payload[kEntryPayloadBytes] = {};
  for (uint8_t i = 0; i < 8; ++i) list.add(kEntryDisplay, payload, 22);
  for (uint8_t i = 0; i < 8; ++i) list.add(kEntryLedGroup, payload, 13);
  list.add(kEntryFirmware, payload, 58);
  const uint8_t leftOut = addPlaces(list, layout, places, 4);
  uint8_t pages = 0;
  const std::vector<uint8_t> all = read(list, &pages);
  unsigned told = 0;
  for (size_t i = 0; i < all.size(); i += 2u + all[i + 1]) {
    if (all[i] == kEntryPlaces) told += (all[i + 1] - 3) / all[i + 4];
  }
  printf("      %u bytes, %u pages, %u places told, %u left out\n", static_cast<unsigned>(all.size()), pages, told,
         leftOut);
  expect(pages <= kMaxPages, "full: no more pages than the PC reads");
  expect(told + leftOut == 32 + 4 + 16 + 8 + 8 + 4 + 4 + 8, "full: every place is told or counted as left out");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1 && strcmp(argv[1], "bytes") == 0) {
    Layout layout;
    PartPlaces places;
    everything(layout, places);
    uint8_t descriptor[kMaxDescriptor];
    const uint16_t length = buildDescriptor(layout, descriptor);
    for (uint16_t i = 0; i < length; ++i) printf("%02x", descriptor[i]);
    printf("\n");
    uint8_t leftOut = 0, pages = 0;
    for (uint8_t value : describe(layout, places, &leftOut, &pages)) printf("%02x", value);
    printf("0000\n");
    return 0;
  }
  keypad();
  nothingSaid();
  turned();
  full();
  printf(failures == 0 ? "\nall good\n" : "\n%d failed\n", failures);
  return failures == 0 ? 0 : 1;
}
