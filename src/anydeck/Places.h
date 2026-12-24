// The parts' places as the PC is told them: capability entry 0x07. Which part
// is meant is said the way the report descriptor names it - its report, usage
// page and usage - so this goes by the same Layout the descriptor is built
// from.
//
// Kept free of Arduino so it compiles on a PC too: test/places checks the
// bytes there.

#pragma once

#include <stdint.h>

#include "Capabilities.h"
#include "Layout.h"
#include "Place.h"

namespace anydeck {
namespace detail {

constexpr uint8_t kMaxLedGroups = 8;
constexpr uint8_t kMaxLedMatrices = 4;

// Every part's place, in the order the parts were given, each kind on its
// own: as many as the Layout says, null for none.
struct PartPlaces {
  const Place* keys[kMaxKeys] = {};
  const Place* encoders[kMaxEncoders] = {};
  const Place* toggles[kMaxToggles] = {};
  const Place* threeWays[kMaxToggles] = {};
  const Place* analogs[kMaxAnalogs] = {};
  const Place* lamps[kMaxLamps] = {};
  const Place* displays[kMaxDisplays] = {};
  const Place* matrices[kMaxLedMatrices] = {};
  const Place* groups[kMaxLedGroups] = {};
};

// Adds the entries for every part that has a place. `displays`: how many the
// device has of its own - the matrices are counted on after them. Returns how
// many places did not fit into the list.
uint8_t addPlaces(CapabilityList& list, const Layout& layout, const PartPlaces& places, uint8_t displays);

}  // namespace detail
}  // namespace anydeck
