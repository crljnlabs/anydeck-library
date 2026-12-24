#include "Capabilities.h"

#include <string.h>

namespace anydeck {
namespace detail {

namespace {

uint8_t* put16(uint8_t* at, uint16_t value) {
  at[0] = static_cast<uint8_t>(value & 0xFF);
  at[1] = static_cast<uint8_t>(value >> 8);
  return at + 2;
}

// "More" with the next page's number: what ends a page that is not the last.
constexpr uint8_t kMoreBytes = 3;
constexpr uint8_t kEndBytes = 2;

}  // namespace

uint8_t writeDisplayEntry(const DisplayEntry& entry, uint8_t* out) {
  uint8_t all[22] = {};
  uint8_t* at = all;
  at = put16(at, entry.width);
  at = put16(at, entry.height);
  *at++ = entry.pixelFormat;
  *at++ = entry.index;
  *at++ = entry.rotation;
  *at++ = entry.cornerRadius;
  at = put16(at, entry.physicalWidthTenthMm);
  at = put16(at, entry.physicalHeightTenthMm);
  *at++ = entry.flags;
  at = put16(at, entry.keepKb);
  *at++ = entry.shape;
  *at++ = entry.refresh;
  *at++ = entry.fullTenths;
  *at++ = entry.partialTenths;
  *at++ = entry.partialsBeforeFull;
  put16(at, entry.light);
  const uint8_t length = entry.length < 5 ? 5 : (entry.length > sizeof(all) ? sizeof(all) : entry.length);
  memcpy(out, all, length);
  return length;
}

uint8_t writeLedGroupEntry(const LedGroupEntry& entry, uint8_t* out) {
  uint8_t* at = out;
  at = put16(at, entry.count);
  *at++ = entry.colour;
  *at++ = entry.shape;
  *at++ = entry.index;
  at = put16(at, static_cast<uint16_t>(entry.startAngle % 360));
  *at++ = entry.direction;
  at = put16(at, entry.sizeTenthMm);
  *at++ = entry.minFrameMs;
  put16(at, entry.light);
  return kLedGroupEntryBytes;
}

bool CapabilityList::add(uint8_t type, const uint8_t* payload, uint8_t length) {
  if (length_ + 2u + length > kCapacity) {
    return false;
  }
  bytes_[length_++] = type;
  bytes_[length_++] = length;
  memcpy(bytes_ + length_, payload, length);
  length_ += length;
  uint16_t from = 0, to = 0;
  if (span(kMaxPages, from, to)) {
    length_ = static_cast<uint16_t>(length_ - length - 2);
    return false;
  }
  return true;
}

bool CapabilityList::span(uint8_t number, uint16_t& from, uint16_t& to) const {
  uint8_t page = 0;
  uint16_t start = 0;  // of the current page
  uint16_t at = 0;
  while (at < length_) {
    const uint16_t entry = static_cast<uint16_t>(2 + bytes_[at + 1]);
    // Room for this entry and the "more" (or the end) after it.
    if (at > start && (at - start) + entry + kMoreBytes > kPageBytes) {
      if (page == number) {
        from = start;
        to = at;
        return true;
      }
      ++page;
      start = at;
    }
    at = static_cast<uint16_t>(at + entry);
  }
  if (page != number) {
    return false;
  }
  from = start;
  to = length_;
  return true;
}

uint8_t CapabilityList::pages() const {
  uint8_t count = 1;
  uint16_t from = 0, to = 0;
  while (count < kMaxPages && span(count, from, to)) {
    ++count;
  }
  return count;
}

uint16_t CapabilityList::page(uint8_t number, uint8_t* out, uint16_t room) const {
  uint16_t from = 0, to = 0;
  if (number >= kMaxPages || !span(number, from, to)) {
    return 0;
  }
  const bool last = to >= length_ || number + 1 >= kMaxPages;
  const uint16_t length = static_cast<uint16_t>(to - from + (last ? kEndBytes : kMoreBytes));
  if (room < length) {
    return 0;
  }
  memcpy(out, bytes_ + from, to - from);
  uint16_t at = static_cast<uint16_t>(to - from);
  if (last) {
    out[at++] = kEntryEnd;
    out[at++] = 0;
  } else {
    out[at++] = kEntryMore;
    out[at++] = 1;
    out[at++] = static_cast<uint8_t>(number + 1);
  }
  return at;
}

}  // namespace detail
}  // namespace anydeck
