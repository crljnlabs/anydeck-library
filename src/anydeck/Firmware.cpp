#include "Firmware.h"

#include <string.h>

namespace anydeck {
namespace detail {

namespace {

constexpr const char* kStart = "ANYDECK-FIRMWARE{";
constexpr const char* kFields[] = {"device=", "board=", "revision=", "version="};

}  // namespace

uint8_t writeFirmwareEntry(const char* text, uint8_t* out, uint8_t room) {
  if (text == nullptr || strncmp(text, kStart, strlen(kStart)) != 0) {
    return 0;
  }
  const char* at = text + strlen(kStart);
  uint8_t length = 0;
  bool first = true;
  for (const char* field : kFields) {
    if (strncmp(at, field, strlen(field)) != 0) {
      return 0;
    }
    at += strlen(field);
    if (!first) {
      if (length >= room) {
        return 0;
      }
      out[length++] = 0;
    }
    first = false;
    while (*at != ';' && *at != '}') {
      if (*at == '\0' || length >= room) {
        return 0;
      }
      out[length++] = static_cast<uint8_t>(*at++);
    }
    ++at;  // past the ; or the }
  }
  return length;
}

}  // namespace detail
}  // namespace anydeck
