#include "PaintedPicture.h"

#include <string.h>

namespace anydeck {
namespace detail {

namespace {

constexpr uint8_t kRgb565 = 1;

uint16_t le16(const uint8_t* at) { return static_cast<uint16_t>(at[0] | (at[1] << 8)); }

uint32_t le32(const uint8_t* at) {
  return static_cast<uint32_t>(at[0]) | (static_cast<uint32_t>(at[1]) << 8) |
         (static_cast<uint32_t>(at[2]) << 16) | (static_cast<uint32_t>(at[3]) << 24);
}

uint32_t rowBytes(uint16_t width) { return (width + 7u) / 8u; }

}  // namespace

uint32_t PaintedPicture::frameBytes(uint16_t width, uint16_t height, uint8_t pixelFormat) {
  return pixelFormat == kRgb565 ? static_cast<uint32_t>(width) * height * 2 : rowBytes(width) * height;
}

void PaintedPicture::begin(uint16_t width, uint16_t height, uint8_t pixelFormat, uint8_t* pending, uint8_t* shown,
                           uint8_t* staging) {
  width_ = width;
  height_ = height;
  format_ = pixelFormat;
  pending_ = pending;
  shown_ = shown;
  staging_ = staging;
  const uint32_t bytes = frameBytes(width, height, pixelFormat);
  memset(pending_, 0, bytes);
  memset(shown_, 0, bytes);
  changed_ = false;
  receiving_ = false;
}

void PaintedPicture::receive(const uint8_t* packet, uint16_t length) {
  if (pending_ == nullptr || length == 0) {
    return;
  }
  switch (packet[0]) {
    case kPacketPaint:
      startPaint(packet + 1, static_cast<uint16_t>(length - 1));
      break;
    case kPacketData:
      data(packet + 1, static_cast<uint16_t>(length - 1));
      break;
    case kPacketClear:
      memset(pending_, 0, frameBytes(width_, height_, format_));
      changed_ = true;
      break;
    default:
      break;
  }
}

void PaintedPicture::startPaint(const uint8_t* payload, uint16_t length) {
  receiving_ = false;
  if (length < 13) {
    return;
  }
  const uint16_t x = le16(payload + 1), y = le16(payload + 3);
  const uint16_t w = le16(payload + 5), h = le16(payload + 7);
  const uint32_t bytes = le32(payload + 9);
  // A rectangle lies within the display.
  if (w == 0 || h == 0 || bytes == 0 || static_cast<uint32_t>(x) + w > width_ ||
      static_cast<uint32_t>(y) + h > height_) {
    return;
  }
  x_ = x;
  y_ = y;
  w_ = w;
  h_ = h;
  bytesLeft_ = bytes;
  wanted_ = frameBytes(w, h, format_);
  written_ = 0;
  nextNumber_ = 0;
  needHeader_ = true;
  literalsLeft_ = 0;
  repeatCount_ = 0;
  unitFill_ = 0;
  receiving_ = true;
}

void PaintedPicture::data(const uint8_t* payload, uint16_t length) {
  if (!receiving_ || length < 2) {
    return;
  }
  if (le16(payload) != nextNumber_) {
    receiving_ = false;  // a packet went missing: the rectangle is not taken
    ++dropped_;
    return;
  }
  ++nextNumber_;
  for (uint16_t i = 2; i < length && receiving_; ++i) {
    if (bytesLeft_ == 0) {
      receiving_ = false;  // the data ran out before the pixels did
      ++dropped_;
      return;
    }
    --bytesLeft_;
    decode(payload[i]);
    if (written_ >= wanted_) {
      receiving_ = false;
      commit();
      return;
    }
  }
}

void PaintedPicture::decode(uint8_t byte) {
  if (needHeader_) {
    if (byte < 128) {
      literalsLeft_ = static_cast<uint8_t>(byte + 1);
      repeatCount_ = 0;
    } else {
      repeatCount_ = static_cast<uint8_t>(byte - 126);
      literalsLeft_ = 0;
    }
    needHeader_ = false;
    unitFill_ = 0;
    return;
  }
  const uint8_t unitBytes = format_ == kRgb565 ? 2 : 1;
  unit_[unitFill_++] = byte;
  if (unitFill_ < unitBytes) {
    return;
  }
  unitFill_ = 0;
  if (repeatCount_ > 0) {
    for (uint8_t n = 0; n < repeatCount_; ++n) {
      for (uint8_t b = 0; b < unitBytes; ++b) {
        put(unit_[b]);
      }
    }
    repeatCount_ = 0;
    needHeader_ = true;
    return;
  }
  for (uint8_t b = 0; b < unitBytes; ++b) {
    put(unit_[b]);
  }
  if (--literalsLeft_ == 0) {
    needHeader_ = true;
  }
}

void PaintedPicture::put(uint8_t byte) {
  if (written_ < wanted_) {
    staging_[written_++] = byte;
  }
}

void PaintedPicture::commit() {
  if (format_ == kRgb565) {
    for (uint16_t row = 0; row < h_; ++row) {
      memcpy(pending_ + (static_cast<uint32_t>(y_ + row) * width_ + x_) * 2,
             staging_ + static_cast<uint32_t>(row) * w_ * 2, static_cast<uint32_t>(w_) * 2);
    }
  } else {
    const uint32_t from = rowBytes(w_), to = rowBytes(width_);
    for (uint16_t row = 0; row < h_; ++row) {
      const uint8_t* source = staging_ + row * from;
      uint8_t* target = pending_ + static_cast<uint32_t>(y_ + row) * to;
      for (uint16_t col = 0; col < w_; ++col) {
        const bool on = (source[col / 8] >> (7 - col % 8)) & 1;
        const uint16_t x = static_cast<uint16_t>(x_ + col);
        const uint8_t bit = static_cast<uint8_t>(0x80 >> (x % 8));
        target[x / 8] = on ? (target[x / 8] | bit) : (target[x / 8] & ~bit);
      }
    }
  }
  changed_ = true;
}

bool PaintedPicture::show() {
  if (pending_ == nullptr || !changed_) {
    return false;
  }
  memcpy(shown_, pending_, frameBytes(width_, height_, format_));
  changed_ = false;
  return true;
}

void PaintedPicture::dark() {
  if (pending_ == nullptr) {
    return;
  }
  // What was painted stays: the PC may paint only what changed when it
  // draws again. The next "show" with something new brings it all back.
  memset(shown_, 0, frameBytes(width_, height_, format_));
  receiving_ = false;
}

bool PaintedPicture::lit(const uint8_t* frame, uint16_t width, uint16_t x, uint16_t y) {
  return (frame[static_cast<uint32_t>(y) * rowBytes(width) + x / 8] >> (7 - x % 8)) & 1;
}

uint16_t PaintedPicture::colour(const uint8_t* frame, uint16_t width, uint16_t x, uint16_t y) {
  return le16(frame + (static_cast<uint32_t>(y) * width + x) * 2);
}

}  // namespace detail
}  // namespace anydeck
