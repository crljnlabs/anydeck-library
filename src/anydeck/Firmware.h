// What a firmware is: which device it is for, on which board, for which
// revision of the circuit board, and its version.
//
//   Anydeck device({
//       .manufacturer = "me",
//       .product = "my-pad",
//       .firmware = ANYDECK_FIRMWARE("my-pad", "s3-supermini", "1.0.0", "1.2.0"),
//   }, ...);
//
// All of it is optional. With it, anydeck picks the right file of a release by
// itself, shows the version that is installed and says when there is a newer
// one. Without it everything works as before, and the user picks the file.
//
// The macro makes one text of the four, a string literal. It lands in the
// .bin as it is written here, so anydeck finds it in a file nobody has
// flashed yet, and the device tells the same four over USB (capability entry
// 0x06). One place for both, so they cannot say different things.
//
// Kept free of Arduino so it compiles on a PC too: test/firmware checks it.
#pragma once

#include <stdint.h>

// `device`    what the firmware is for, the same in every version: my-pad
// `board`     the ESP32 board, its chip first: s3-supermini, s3-n16r8
// `revision`  of the circuit board the ESP32 sits on: 1.0.0. Another revision
//             may have its keys on other pins
// `version`   of the firmware: 1.2.0
// Lower case letters, digits, dots and hyphens; "" for what you do not want to
// say. Together at most 55 characters, or the device does not report them.
#define ANYDECK_FIRMWARE(device, board, revision, version) \
  "ANYDECK-FIRMWARE{device=" device ";board=" board ";revision=" revision ";version=" version "}"

namespace anydeck {
namespace detail {

// Capability entry 0x06's payload from the macro's text: device, board,
// revision and version, a zero byte between two. Returns its length; 0 when
// `text` is none of the macro's or does not fit into `room`.
uint8_t writeFirmwareEntry(const char* text, uint8_t* out, uint8_t room);

}  // namespace detail
}  // namespace anydeck
