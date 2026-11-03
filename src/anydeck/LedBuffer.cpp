#include "LedBuffer.h"

#include <string.h>

namespace anydeck {
namespace detail {

namespace {

uint16_t le16(const uint8_t* at) { return static_cast<uint16_t>(at[0] | (at[1] << 8)); }

}  // namespace

void LedBuffer::begin(uint16_t count, uint8_t bytesPerLed, uint8_t* pending, uint8_t* shown) {
  count_ = count;
  bytesPerLed_ = bytesPerLed;
  pending_ = pending;
  shown_ = shown;
  memset(pending_, 0, bytes());
  memset(shown_, 0, bytes());
}

void LedBuffer::receive(const uint8_t* packet, uint16_t length) {
  if (pending_ == nullptr || length < 1) {
    return;
  }
  if (packet[0] == kPacketLedColours && length >= 5) {
    const uint16_t available = static_cast<uint16_t>((length - 5) / bytesPerLed_);
    write(le16(packet + 2), packet[4], packet + 5, available, false);
  } else if (packet[0] == kPacketLedFill && length >= 6u + bytesPerLed_) {
    write(le16(packet + 2), le16(packet + 4), packet + 6, 1, true);
  }
}

void LedBuffer::write(uint16_t first, uint32_t many, const uint8_t* colours, uint16_t available, bool same) {
  if (!same && many > available) {
    many = available;  // a count beyond the packet: only what came
  }
  for (uint32_t n = 0; n < many; ++n) {
    const uint32_t led = first + n;
    if (led >= count_) {
      return;
    }
    memcpy(pending_ + led * bytesPerLed_, colours + (same ? 0 : n * bytesPerLed_), bytesPerLed_);
  }
}

bool LedBuffer::show() {
  if (pending_ == nullptr || memcmp(pending_, shown_, bytes()) == 0) {
    return false;
  }
  memcpy(shown_, pending_, bytes());
  return true;
}

bool LedBuffer::dark() {
  if (pending_ == nullptr) {
    return false;
  }
  memset(pending_, 0, bytes());
  bool lit = false;
  for (uint32_t i = 0; i < bytes() && !lit; ++i) {
    lit = shown_[i] != 0;
  }
  memset(shown_, 0, bytes());
  return lit;
}

uint32_t LedBuffer::milliamps(const uint8_t* colours, uint32_t bytes) {
  uint32_t sum = 0;
  for (uint32_t i = 0; i < bytes; ++i) {
    sum += colours[i];
  }
  return (sum * kMilliampsPerChannel + 127) / 255;
}

}  // namespace detail
}  // namespace anydeck
