// Whether the anydeck program has the device open.

#pragma once

namespace anydeck {
namespace detail {

// Set on the USB task when the PC asks where the inputs stand. anydeck does
// that once, when it opens a device to keep it - a device it only looks at
// (not claimed by the user) is described and closed again without it. Cleared
// when the computer lets go of the bus.
//
// Nothing tells the device that anydeck quit: until the bus goes, it stays set.
bool anydeckOpened();
void setAnydeckOpened(bool opened);

}  // namespace detail
}  // namespace anydeck
