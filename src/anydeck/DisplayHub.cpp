#include "DisplayHub.h"

#include <new>
#include <tusb.h>

#include "Capabilities.h"
#include "DisplayFeed.h"
#include "PaintedFeed.h"

namespace anydeck {
namespace detail {

namespace {

// How long the boot screen's wheel turns for a PC that does not draw.
constexpr uint32_t kBootWaitMs = 8000;

// The room for kept pictures: half the PSRAM, at most 1 MB - the frame and
// the pieces shown live in the rest.
uint16_t keepKb() {
  const uint32_t half = ESP.getPsramSize() / 2 / 1024;
  return static_cast<uint16_t>(half > 1024 ? 1024 : half);
}

}  // namespace

// --- putting the device together (global constructor) -------------------------

bool DisplayHub::add(Display& display) {
  if (count_ >= kMaxDisplays) {
    return false;
  }
  displays_[count_++] = &display;
  return true;
}

// --- setup() -------------------------------------------------------------------

void DisplayHub::begin() {
  // The first colour display that wants the boot screen gets it; the others
  // show their own screens meanwhile. Every feed holds the PC's pictures
  // until the boot screen ends, so all of them change at once. The waiting
  // screen goes on the first colour display: an OLED is too small for it.
  for (uint8_t i = 0; i < count_; ++i) {
    if (!displays_[i]->oneBit()) {
      if (!displays_[i]->ownScreenChosen_) {
        displays_[i]->ownScreen_ = &waitingScreen_;
      }
      break;
    }
  }
  uint16_t fadeMs = 0;
  for (uint8_t i = 0; i < count_; ++i) {
    Display& display = *displays_[i];
    const DisplayConfig& config = display.config();
    display.brightnessAwake_ = config.brightness;
    if (!display.begin()) {
      Serial.printf("display %u: could not start - no bus left for its pins, or no OLED answering\n", i);
      continue;
    }
    // Colour displays take pieces, OLEDs painted pictures.
    Feed* feed = display.oneBit() ? static_cast<Feed*>(new (std::nothrow) PaintedFeed)
                                  : new (std::nothrow) DisplayFeed;
    if (feed == nullptr || !feed->begin(display)) {
      Serial.printf("display %u: no memory for its pictures - the PC cannot draw on it\n", i);
    }
    display.feed_ = feed;  // from now on the USB task hands it packets
    // The boot screen fades its logo in itself, on a ground that is nearly
    // black: the light can come up at once.
    if (bootDisplay_ == nullptr && config.bootScreen && !display.oneBit() && boot_.begin(display)) {
      bootDisplay_ = &display;
      display.setBrightness(config.brightness);
      continue;
    }
    showOwnScreen(display);
    if (display.dimmable() && config.fadeInMs > fadeMs) {
      fadeMs = config.fadeInMs;
    }
  }
  for (uint8_t i = 0; i < count_; ++i) {
    if (displays_[i]->feed_ != nullptr) {
      displays_[i]->feed_->setHeld(bootDisplay_ != nullptr);
    }
  }

  // The others fade in together, each over its own fadeInMs.
  constexpr uint8_t kSteps = 32;
  for (uint8_t step = 1; step <= kSteps; ++step) {
    const uint32_t at = static_cast<uint32_t>(fadeMs) * step / kSteps;
    for (uint8_t i = 0; i < count_; ++i) {
      Display& display = *displays_[i];
      if (&display == bootDisplay_ || !display.begun_) {
        continue;
      }
      const DisplayConfig& config = display.config();
      const uint32_t share = config.fadeInMs == 0 || !display.dimmable() || at >= config.fadeInMs
                                 ? 255
                                 : at * 255 / config.fadeInMs;
      display.setBrightness(static_cast<uint8_t>(config.brightness * share / 255));
    }
    if (fadeMs > 0) {
      delay(fadeMs / kSteps);
    }
  }
}

void DisplayHub::printSizes() const {
  for (uint8_t i = 0; i < count_; ++i) {
    Serial.printf(", %dx%d display", displays_[i]->width(), displays_[i]->height());
  }
}

void DisplayHub::showOwnScreen(Display& display) {
  if (display.ePaper()) {
    return;  // the glass keeps what it showed: there is no own screen
  }
  if (display.ownScreen_ != nullptr) {
    display.ownScreen_->begin(display);
  } else {
    display.gfx().fillScreen(static_cast<uint16_t>(0));
  }
}

// --- the main loop -------------------------------------------------------------

void DisplayHub::onKey(uint8_t index, bool pressed) {
  for (uint8_t d = 0; d < count_; ++d) {
    if (displays_[d]->ownScreen_ != nullptr) {
      displays_[d]->ownScreen_->onKey(index, pressed);
    }
  }
}

void DisplayHub::onEncoderTurn(uint8_t index, int8_t direction, int32_t position) {
  for (uint8_t d = 0; d < count_; ++d) {
    if (displays_[d]->ownScreen_ != nullptr) {
      displays_[d]->ownScreen_->onEncoderTurn(index, direction, position);
    }
  }
}

void DisplayHub::onEncoderButton(uint8_t index, bool pressed) {
  for (uint8_t d = 0; d < count_; ++d) {
    if (displays_[d]->ownScreen_ != nullptr) {
      displays_[d]->ownScreen_->onEncoderButton(index, pressed);
    }
  }
}

bool DisplayHub::update(bool awake) {
  bool ownScreen = false;
  for (uint8_t i = 0; i < count_; ++i) {
    Display& display = *displays_[i];
    if (!display.begun_ || display.feed_ == nullptr) {
      continue;
    }
    if (display.feed_->takeOwnScreenRequest()) {
      if (&display == bootDisplay_) {
        endBoot();  // ends on the own screen, drawn there
      } else {
        showOwnScreen(display);
      }
      ownScreen = true;
    }
    applyPcBrightness(display, awake);
  }
  if (bootDisplay_ != nullptr && updateBoot()) {
    ownScreen = true;
  }
  for (uint8_t i = 0; i < count_; ++i) {
    Display& display = *displays_[i];
    if (!display.begun_ || display.feed_ == nullptr) {
      continue;
    }
    const bool pcPicture = display.feed_->update();
    display.ownScreenShown_ = &display != bootDisplay_ && !pcPicture;
    if (display.ownScreenShown_ && display.ownScreen_ != nullptr && awake && !display.asleep_) {
      display.ownScreen_->update();
    }
  }
  return ownScreen;
}

void DisplayHub::applyPcBrightness(Display& display, bool awake) {
  const int16_t brightness = display.feed_->takeBrightness();
  if (brightness < 0) {
    return;
  }
  // The PC decides about a display it set: asleep, the value waits for the
  // wake; awake, it takes effect - 0 putting the panel to sleep as well.
  display.brightnessAwake_ = static_cast<uint8_t>(brightness);
  if (awake && !display.asleep_) {
    display.setBrightness(display.brightnessAwake_);
  }
}

void DisplayHub::suspend() {
  for (uint8_t i = 0; i < count_; ++i) {
    displays_[i]->setBrightness(0);
  }
}

void DisplayHub::resume() {
  for (uint8_t i = 0; i < count_; ++i) {
    Display& display = *displays_[i];
    display.asleep_ = false;
    if (display.begun_) {
      display.setBrightness(display.brightnessAwake_);
    }
  }
}

void DisplayHub::sleepWhenIdle(bool activity, uint32_t idleMs) {
  for (uint8_t i = 0; i < count_; ++i) {
    Display& display = *displays_[i];
    const uint32_t sleepAfter = display.config().sleepAfterMs;
    if (display.asleep_ && (activity || !display.ownScreenShown_)) {
      display.asleep_ = false;
      display.setBrightness(display.brightnessAwake_);
    } else if (!display.asleep_ && sleepAfter > 0 && display.ownScreenShown_ && idleMs >= sleepAfter) {
      display.asleep_ = true;
      display.setBrightness(0);
    }
  }
}

uint32_t DisplayHub::milliamps() const {
  uint32_t milliamps = 0;
  for (uint8_t i = 0; i < count_; ++i) {
    milliamps += displays_[i]->milliamps();
  }
  return milliamps;
}

void DisplayHub::reportOverSerial() const {
  for (uint8_t i = 0; i < count_; ++i) {
    const Display& display = *displays_[i];
    Serial.printf("display %u: %s, %lu pieces refused for memory, %lu dropped\n", i,
                  !display.begun_ ? "not started" : display.asleep_ ? "asleep" : "awake",
                  static_cast<unsigned long>(display.feed_ != nullptr ? display.feed_->refusedForMemory() : 0),
                  static_cast<unsigned long>(display.feed_ != nullptr ? display.feed_->dropped() : 0));
  }
}

// --- the boot screen -------------------------------------------------------------

bool DisplayHub::updateBoot() {
  boot_.update();
  if (!boot_.animationDone()) {
    return false;
  }
  // The PC's first picture ends it, on any display, and every display shows
  // its whole at once. So does no computer at all - a power bank - or one
  // that sends nothing: anydeck is not running there.
  bool picture = false;
  for (uint8_t i = 0; i < count_; ++i) {
    picture = picture || (displays_[i]->feed_ != nullptr && displays_[i]->feed_->hasPicture());
  }
  if (picture || !tud_mounted() || boot_.waitingMs() >= kBootWaitMs) {
    endBoot();
    return true;
  }
  return false;
}

void DisplayHub::endBoot() {
  Display& display = *bootDisplay_;
  bootDisplay_ = nullptr;
  boot_.end();
  for (uint8_t i = 0; i < count_; ++i) {
    if (displays_[i]->feed_ != nullptr) {
      displays_[i]->feed_->setHeld(false);
    }
  }
  if (display.feed_ == nullptr || !display.feed_->hasPicture()) {
    showOwnScreen(display);
  }
}

// --- the USB task ----------------------------------------------------------------

void DisplayHub::describe(CapabilityList& list) const {
  // The room for kept pictures is shared out evenly between the colour
  // displays: an OLED keeps none.
  uint8_t colour = 0;
  for (uint8_t i = 0; i < count_; ++i) {
    colour += displays_[i]->oneBit() ? 0 : 1;
  }
  const uint16_t keep = colour > 0 ? keepKb() / colour : 0;
  for (uint8_t i = 0; i < count_; ++i) {
    const Display& display = *displays_[i];
    const DisplayConfig& config = display.config();
    DisplayEntry entry;
    entry.width = static_cast<uint16_t>(display.width());
    entry.height = static_cast<uint16_t>(display.height());
    entry.index = i;
    entry.rotation = config.rotation;
    entry.cornerRadius = config.cornerRadius;
    entry.physicalWidthTenthMm = config.physicalWidthTenthMm;
    entry.physicalHeightTenthMm = config.physicalHeightTenthMm;
    const uint8_t dimmable = display.dimmable() ? kFlagDimmable : 0;
    if (display.oneBit()) {
      // Painted in one bit, every field up to the colour of its light.
      entry.pixelFormat = kPixelFormatOneBit;
      entry.flags = static_cast<uint8_t>(kFlagPainted | dimmable);
      entry.light = config.lightColour;
      if (const EPaperDriver* paper = display.ePaperDriver()) {
        // Rounded up: anydeck waits at least this long between pictures.
        const auto tenths = [](uint16_t ms) { return static_cast<uint8_t>(ms / 100 + 1 > 255 ? 255 : ms / 100 + 1); };
        entry.refresh = static_cast<uint8_t>(kRefreshEPaper | (paper->partial() ? kRefreshPartial : 0));
        entry.fullTenths = tenths(paper->fullMs());
        entry.partialTenths = tenths(paper->partialMs());
        entry.partialsBeforeFull = display.partialsBeforeFull_;
      }
      entry.length = 22;
    } else {
      // Mandatory fields first, then the optional ones in a fixed order, up
      // to the room for kept pictures: what a colour display has always said.
      entry.pixelFormat = kPixelFormatRgb565;
      entry.flags = static_cast<uint8_t>(kFlagPieces | kFlagPacks | (keep > 0 ? kFlagKeeps : 0) | dimmable);
      entry.keepKb = keep;
      entry.length = 15;
    }
    uint8_t payload[22];
    list.add(kEntryDisplay, payload, writeDisplayEntry(entry, payload));
  }
}

void DisplayHub::receiveAll(const uint8_t* packet, uint16_t length) {
  for (uint8_t i = 0; i < count_; ++i) {
    Feed* feed = displays_[i]->feed_;
    if (feed != nullptr) {
      feed->receive(packet, length);
    }
  }
}

void DisplayHub::receive(uint8_t display, const uint8_t* packet, uint16_t length) {
  if (display >= count_) {
    return;
  }
  Feed* feed = displays_[display]->feed_;
  if (feed != nullptr) {
    feed->receive(packet, length);
  }
}

}  // namespace detail
}  // namespace anydeck
