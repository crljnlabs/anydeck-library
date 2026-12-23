// Checks what a firmware says about itself on a PC, no board needed:
//
//   c++ -std=c++17 -I src test/firmware/firmware_test.cpp src/anydeck/Firmware.cpp -o /tmp/firmware_test && /tmp/firmware_test
//
// anydeck reads the same two forms: the text in the .bin
// (backend/src/utils/firmware/identity.py) and the capability entry.

#include <stdio.h>
#include <string.h>

#include "anydeck/Firmware.h"

using anydeck::detail::writeFirmwareEntry;

static int failed = 0;

static void check(const char* what, bool good) {
  printf("%s %s\n", good ? "ok   " : "FAIL ", what);
  failed += good ? 0 : 1;
}

int main() {
  uint8_t out[58];

  const char* text = ANYDECK_FIRMWARE("crljn-keypad", "s3-supermini", "1.0.0", "1.2.0");
  check("the text", strcmp(text, "ANYDECK-FIRMWARE{device=crljn-keypad;board=s3-supermini;"
                                 "revision=1.0.0;version=1.2.0}") == 0);

  const char expected[] = "crljn-keypad\0s3-supermini\0" "1.0.0\0" "1.2.0";
  uint8_t length = writeFirmwareEntry(text, out, sizeof(out));
  check("the entry", length == sizeof(expected) - 1 && memcmp(out, expected, length) == 0);

  length = writeFirmwareEntry(ANYDECK_FIRMWARE("my-pad", "", "", "0.1.0"), out, sizeof(out));
  check("left out: board and revision", length == 14 && memcmp(out, "my-pad\0\0\0" "0.1.0", 14) == 0);

  const char* fits = ANYDECK_FIRMWARE("abcdefghijklmnopqrstuvwxyz0123456789-abcde", "s3", "1.0.0", "1.0.0");
  check("as long as an entry holds", writeFirmwareEntry(fits, out, sizeof(out)) == 57);
  const char* tooLong = ANYDECK_FIRMWARE("abcdefghijklmnopqrstuvwxyz0123456789-abcdefg", "s3", "1.0.0", "1.0.0");
  check("too long: not reported", writeFirmwareEntry(tooLong, out, sizeof(out)) == 0);

  check("nothing said", writeFirmwareEntry(nullptr, out, sizeof(out)) == 0);
  check("not the macro's", writeFirmwareEntry("1.2.0", out, sizeof(out)) == 0);
  check("cut off", writeFirmwareEntry("ANYDECK-FIRMWARE{device=a;board=b", out, sizeof(out)) == 0);

  printf(failed ? "%d failed\n" : "all good\n", failed);
  return failed ? 1 : 0;
}
