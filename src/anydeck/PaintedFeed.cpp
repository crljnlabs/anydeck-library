#include "PaintedFeed.h"

#include "Capabilities.h"
#include "Display.h"

namespace anydeck {
namespace detail {

namespace {

void* bigAlloc(size_t bytes) {
  void* memory = ps_malloc(bytes);
  if (memory == nullptr) {
    memory = malloc(bytes);
  }
  if (memory != nullptr) {
    memset(memory, 0, bytes);
  }
  return memory;
}

}  // namespace

bool PaintedFeed::begin(Display& display) {
  display_ = &display;
  const uint16_t width = static_cast<uint16_t>(display.width());
  const uint16_t height = static_cast<uint16_t>(display.height());
  bytes_ = PaintedPicture::frameBytes(width, height, kPixelFormatOneBit);
  // The picture's three frames, the loop's copy, and a row to push.
  auto* memory = static_cast<uint8_t*>(bigAlloc(bytes_ * 4 + width * sizeof(uint16_t)));
  if (memory == nullptr) {
    return false;
  }
  shown_ = memory + bytes_ * 3;
  row_ = reinterpret_cast<uint16_t*>(memory + bytes_ * 4);
  portENTER_CRITICAL(&lock_);
  picture_.begin(width, height, kPixelFormatOneBit, memory, memory + bytes_, memory + bytes_ * 2);
  portEXIT_CRITICAL(&lock_);
  return true;
}

void PaintedFeed::receive(const uint8_t* packet, uint16_t length) {
  if (length == 0 || !picture_.ready()) {
    return;
  }
  portENTER_CRITICAL(&lock_);
  switch (packet[0]) {
    case kPacketShow:
      fresh_ = picture_.show() || fresh_;
      break;
    case kPacketOwnScreen:
      picture_.dark();
      fresh_ = false;
      ownScreenPending_ = true;
      break;
    case kPacketBrightness:
      if (length >= 3) {
        brightnessPending_ = packet[2];
      }
      break;
    case kPacketRefreshFully:
      fullPending_ = true;
      break;
    default:
      picture_.receive(packet, length);  // paint, data, clear; the rest it leaves
      break;
  }
  portEXIT_CRITICAL(&lock_);
}

bool PaintedFeed::update() {
  if (shown_ == nullptr) {
    return false;
  }
  portENTER_CRITICAL(&lock_);
  const bool fresh = fresh_;
  if (fresh) {
    memcpy(shown_, picture_.shown(), bytes_);
    fresh_ = false;
  }
  // Asked for with a picture: it goes with that picture.
  if (fullPending_) {
    fullNext_ = true;
    fullPending_ = false;
  }
  portEXIT_CRITICAL(&lock_);
  if (fresh) {
    everShown_ = true;
    if (held_) {
      pushAll_ = true;  // shown once the hold ends
    } else {
      push(fullNext_);
      fullNext_ = false;
      active_ = true;
    }
  }
  if (pushAll_ && !held_) {
    push(fullNext_);
    fullNext_ = false;
    pushAll_ = false;
    active_ = true;
  }
  return active_;
}

void PaintedFeed::push(bool full) {
  if (detail::EPaperDriver* paper = display_->ePaperDriver()) {
    // The glass refreshes - partly, unless asked for all of it. It blocks the
    // loop meanwhile; packets keep coming in on the USB task, and the newest
    // picture goes out after.
    paper->show(shown_, picture_.width(), picture_.height(), full);
    return;
  }
  // The whole picture: an OLED's is a kilobyte or so, and the panel keeps a
  // copy of its own that it sends on only where something changed.
  lgfx::LGFX_Device& gfx = display_->gfx();
  const uint16_t width = picture_.width();
  const uint16_t height = picture_.height();
  gfx.startWrite();
  gfx.setAddrWindow(0, 0, width, height);
  for (uint16_t y = 0; y < height; ++y) {
    for (uint16_t x = 0; x < width; ++x) {
      row_[x] = PaintedPicture::lit(shown_, width, x, y) ? 0xFFFF : 0x0000;
    }
    gfx.writePixels(reinterpret_cast<const lgfx::rgb565_t*>(row_), width);
  }
  gfx.endWrite();
}

int16_t PaintedFeed::takeBrightness() {
  portENTER_CRITICAL(&lock_);
  const int16_t brightness = brightnessPending_;
  brightnessPending_ = -1;
  portEXIT_CRITICAL(&lock_);
  return brightness;
}

bool PaintedFeed::takeOwnScreenRequest() {
  portENTER_CRITICAL(&lock_);
  const bool requested = ownScreenPending_;
  ownScreenPending_ = false;
  portEXIT_CRITICAL(&lock_);
  if (requested) {
    active_ = false;
    pushAll_ = false;
  }
  return requested;
}

}  // namespace detail
}  // namespace anydeck
