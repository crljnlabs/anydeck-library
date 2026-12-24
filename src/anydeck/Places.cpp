#include "Places.h"

namespace anydeck {
namespace detail {

namespace {

// Usage pages, one byte in the entry.
constexpr uint8_t kPageDesktop = 0x01;
constexpr uint8_t kPageLed = 0x08;
constexpr uint8_t kPageButton = 0x09;

// Report id of a part that has none: the entry type stands in for the page.
constexpr uint8_t kNoReport = 0;

// Before the parts: report id, usage page, bytes per part.
constexpr uint8_t kHeadBytes = 3;
constexpr uint8_t kPlaceBytes = 4;
constexpr uint8_t kSizedPlaceBytes = 6;

// Collects parts whose id starts alike into entries as full as they go.
class PlaceWriter {
 public:
  // A sized place takes two bytes more, for every part of its entry: the two
  // kinds are written one after the other, each in entries of its own.
  PlaceWriter(CapabilityList& list, bool sized)
      : list_(list), sized_(sized), step_(sized ? kSizedPlaceBytes : kPlaceBytes) {}

  // `which`: 0 for the first of several parts of the same usage in a report.
  void add(uint8_t report, uint8_t page, uint8_t usage, uint8_t which, const Place* place) {
    if (place == nullptr || !place->given || place->sized() != sized_) {
      return;
    }
    if (length_ > 0 && (payload_[0] != report || payload_[1] != page || length_ + step_ > kEntryPayloadBytes)) {
      flush();
    }
    if (length_ == 0) {
      payload_[length_++] = report;
      payload_[length_++] = page;
      payload_[length_++] = step_;
    }
    payload_[length_++] = usage;
    payload_[length_++] = place->column;
    payload_[length_++] = place->row;
    payload_[length_++] = static_cast<uint8_t>(place->turns | (which << 2));
    if (sized_) {
      payload_[length_++] = place->width;
      payload_[length_++] = place->height;
    }
  }

  void flush() {
    if (length_ > 0 && !list_.add(kEntryPlaces, payload_, length_)) {
      leftOut_ = static_cast<uint8_t>(leftOut_ + (length_ - kHeadBytes) / step_);
    }
    length_ = 0;
  }

  uint8_t leftOut() const { return leftOut_; }

 private:
  CapabilityList& list_;
  bool sized_;
  uint8_t step_;
  uint8_t payload_[kEntryPayloadBytes] = {};
  uint8_t length_ = 0;
  uint8_t leftOut_ = 0;
};

// Every part in the order the descriptor has them (Layout.cpp).
void writeAll(PlaceWriter& writer, const Layout& layout, const PartPlaces& places, uint8_t displays) {
  uint8_t button = 1;
  for (uint8_t i = 0; i < layout.keys; ++i) {
    writer.add(kReportInput, kPageButton, button++, 0, places.keys[i]);
  }
  button = static_cast<uint8_t>(button + layout.encoderButtons());
  for (uint8_t i = 0; i < layout.toggles; ++i) {
    writer.add(kReportInput, kPageButton, button++, 0, places.toggles[i]);
  }
  for (uint8_t i = 0; i < layout.threeWays; ++i) {
    writer.add(kReportInput, kPageButton, button++, 0, places.threeWays[i]);
  }

  // An encoder goes by its dial, click button or not - and a potentiometer is
  // a dial too, counted on after the encoders.
  uint8_t dials = 0, sliders = 0;
  for (uint8_t i = 0; i < layout.encoders; ++i) {
    writer.add(kReportInput, kPageDesktop, kUsageDial, dials++, places.encoders[i]);
  }
  for (uint8_t i = 0; i < layout.analogs; ++i) {
    const uint8_t usage = layout.analogUsage[i];
    writer.add(kReportInput, kPageDesktop, usage, usage == kUsageDial ? dials++ : sliders++, places.analogs[i]);
  }

  // A lamp has a report of its own; one with three colours goes by its red.
  for (uint8_t i = 0; i < layout.lamps; ++i) {
    writer.add(static_cast<uint8_t>(kReportFirstLamp + i), kPageLed,
               layout.lampKind[i] == LampKind::kRgb ? kUsageRedChannel : kUsageGenericIndicator, 0, places.lamps[i]);
  }

  for (uint8_t i = 0; i < displays && i < kMaxDisplays; ++i) {
    writer.add(kNoReport, kEntryDisplay, i, 0, places.displays[i]);
  }
  for (uint8_t i = 0; i < kMaxLedMatrices; ++i) {
    writer.add(kNoReport, kEntryDisplay, static_cast<uint8_t>(displays + i), 0, places.matrices[i]);
  }
  for (uint8_t i = 0; i < kMaxLedGroups; ++i) {
    writer.add(kNoReport, kEntryLedGroup, i, 0, places.groups[i]);
  }
  writer.flush();
}

}  // namespace

uint8_t addPlaces(CapabilityList& list, const Layout& layout, const PartPlaces& places, uint8_t displays) {
  PlaceWriter plain(list, false);
  writeAll(plain, layout, places, displays);
  PlaceWriter sized(list, true);
  writeAll(sized, layout, places, displays);
  return static_cast<uint8_t>(plain.leftOut() + sized.leftOut());
}

}  // namespace detail
}  // namespace anydeck
