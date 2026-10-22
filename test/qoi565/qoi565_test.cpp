// Unpacks what anydeck packs as QOI565, on a PC, no board needed:
//
//   c++ -std=c++17 -I src test/qoi565/qoi565_test.cpp -o /tmp/qoi565_test && /tmp/qoi565_test
//
// vectors.h comes from anydeck's packer, so both sides read the format the
// same. Fed one byte at a time, as packets split it anywhere.

#include <stdio.h>

#include <vector>

#include "anydeck/Qoi565.h"
#include "vectors.h"

int main() {
  anydeck::detail::Qoi565 decoder;
  decoder.reset();
  std::vector<uint16_t> pixels;
  for (uint8_t byte : kPacked) {
    decoder.feed(byte, [&](uint16_t pixel, uint8_t count) {
      for (uint8_t i = 0; i < count; ++i) pixels.push_back(pixel);
    });
  }
  const size_t expected = sizeof(kPixels) / sizeof(kPixels[0]);
  if (pixels.size() != expected) {
    printf("FAIL: %zu pixels, wanted %zu\n", pixels.size(), expected);
    return 1;
  }
  for (size_t i = 0; i < expected; ++i) {
    if (pixels[i] != kPixels[i]) {
      printf("FAIL: pixel %zu is 0x%04X, wanted 0x%04X\n", i, pixels[i], kPixels[i]);
      return 1;
    }
  }
  printf("ok: %zu pixels from %zu bytes\n", expected, sizeof(kPacked));
  return 0;
}
