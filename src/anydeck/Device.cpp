#include "Device.h"

#include <USB.h>
#include <esp_heap_caps.h>
#include <esp_private/startup_internal.h>
#include <new>
#include <tusb.h>

// 1 builds the USB stress test (see report()): a report every 10 ms whether
// anything changed or not.
#ifndef ANYDECK_USB_STRESS
#define ANYDECK_USB_STRESS 0
#endif

namespace anydeck {

namespace {

// --- the names, handed to the USB stack -------------------------------------
// The core's USB object takes names and ids until USB.begin(), which the
// core calls in app_main, before setup(). A Device is a global, but setting
// them from its constructor is not safe: global constructors run in link
// order, and should USB's own run after it, it puts its defaults back.
// ESP-IDF's secondary init stage runs after every global constructor and
// before app_main - start_cpu0 calls the core stage, the constructors, the
// secondary stage, then starts the app.
const Identity* gIdentity = nullptr;

// --- the capability report ---------------------------------------------------
// Capabilities.h has the entries and the pages they are answered in.

// The room for kept pictures: half the PSRAM, at most 1 MB - the frame and
// the pieces shown live in the rest.
uint16_t keepKb() {
  const uint32_t half = ESP.getPsramSize() / 2 / 1024;
  return static_cast<uint16_t>(half > 1024 ? 1024 : half);
}

// --- the fast buttons, kept in flash -----------------------------------------
// The setting outlives a power cut and needs no PC to come back.
constexpr const char* kSettingsNamespace = "anydeck";
constexpr const char* kFastButtonsKey = "fast-buttons";

// While the computer sleeps: the processor's speed, and how long the loop
// waits between two looks at the inputs.
constexpr uint32_t kSuspendedCpuMhz = 80;
constexpr uint32_t kSuspendedPassMs = 10;

// How long the boot screen's wheel turns for a PC that does not draw.
constexpr uint32_t kBootWaitMs = 8000;

bool isSet(const uint8_t* mask, uint8_t n) { return (mask[n / 8] >> (n % 8)) & 1; }

const char* reasonName(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "restart by software";
    case ESP_RST_PANIC: return "crash (panic)";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "other watchdog";
    case ESP_RST_BROWNOUT: return "brownout (too little power)";
    case ESP_RST_DEEPSLEEP: return "wake from deep sleep";
    case ESP_RST_USB: return "reset over USB (flashing, for one)";
    case ESP_RST_PWR_GLITCH: return "power glitch";
    case ESP_RST_CPU_LOCKUP: return "processor locked up";
    default: return "unknown";
  }
}

}  // namespace

// The macro defines a static function and a table entry the linker keeps in
// the list of init steps.
ESP_SYSTEM_INIT_FN(anydeck_usb_identity, SECONDARY, BIT(0), 999) {
  if (gIdentity == nullptr) {
    return ESP_OK;
  }
  if (gIdentity->manufacturer != nullptr) {
    USB.manufacturerName(gIdentity->manufacturer);
  }
  if (gIdentity->product != nullptr) {
    USB.productName(gIdentity->product);
  }
  if (gIdentity->vendorId != 0) {
    USB.VID(gIdentity->vendorId);
  }
  if (gIdentity->productId != 0) {
    USB.PID(gIdentity->productId);
  }
  if (gIdentity->serialNumber != nullptr) {
    USB.serialNumber(gIdentity->serialNumber);
  }
  if (gIdentity->canWakeComputer) {
    USB.usbAttributes(USB.usbAttributes() | TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP);
  }
  return ESP_OK;
}

// --- putting the device together (global constructor) -------------------------

void Device::add(Key& key) {
  if (layout_.keys >= kMaxKeys) {
    ++leftOut_;
    return;
  }
  keys_[layout_.keys++] = &key;
}

void Device::add(RotaryEncoder& encoder) {
  if (layout_.encoders >= kMaxEncoders) {
    ++leftOut_;
    return;
  }
  layout_.encoderHasButton[layout_.encoders] = encoder.hasButton();
  encoders_[layout_.encoders++] = &encoder;
}

void Device::add(ToggleSwitch& toggle) {
  if (layout_.toggles >= kMaxToggles) {
    ++leftOut_;
    return;
  }
  toggles_[layout_.toggles++] = &toggle;
}

void Device::addAnalog(detail::AnalogInput& analog) {
  if (layout_.analogs >= kMaxAnalogs) {
    ++leftOut_;
    return;
  }
  layout_.analogUsage[layout_.analogs] = analog.usage();
  analogs_[layout_.analogs++] = &analog;
}

void Device::add(Display& display) {
  if (displayCount_ >= kMaxDisplays) {
    ++leftOut_;
    return;
  }
  displays_[displayCount_++] = &display;
  layout_.display = true;
  static detail::BootScreen boot;
  boot_ = &boot;
  static detail::WaitingScreen waiting;
  waitingScreen_ = &waiting;
}

void Device::add(LedGroup& group) {
  if (!leds_.add(group)) {
    ++leftOut_;
  }
}

void Device::add(LedMatrix& matrix) {
  if (!leds_.add(matrix)) {
    ++leftOut_;
  }
}

void Device::add(detail::LampBase& lamp) {
  if (!leds_.add(lamp)) {
    ++leftOut_;
  }
}

void Device::add(PowerSource& source) {
  if (!leds_.add(source)) {
    ++leftOut_;
  }
}

void Device::finish() {
  // LEDs: the matrices are displays after the device's own, the lamps output
  // reports of their own, and groups or matrices say what they draw.
  leds_.setFirstDisplay(displayCount_);
  layout_.lamps = leds_.lamps();
  for (uint8_t i = 0; i < layout_.lamps; ++i) {
    layout_.lampKind[i] = leds_.lampKind(i);
  }
  layout_.ledPower = leds_.lights();
  layout_.display = displayCount_ > 0 || leds_.lights();
  descriptorLength_ = detail::buildDescriptor(layout_, descriptor_);
  gIdentity = &identity_;
  // Registered from the constructor of a global: USB starts in app_main, and
  // the interface has to be known by then or it never appears.
  static bool registered = false;
  if (!registered) {
    registered = true;
    USBHID::addDevice(this, descriptorLength_);
  }
}

// --- setup() -------------------------------------------------------------------

void Device::begin() {
  startedBecause_ = esp_reset_reason();
  Serial.begin(115200);
  if (leftOut_ > 0) {
    Serial.printf("anydeck: %u parts left out - more than one device takes\n", leftOut_);
  }

  beginDisplays();
  leds_.begin(startedBecause_ == ESP_RST_BROWNOUT, displayMilliamps());

  cpuMhzAwake_ = getCpuFrequencyMhz();
  lastActivityMs_ = millis();

  hid_.begin();

  for (uint8_t i = 0; i < layout_.encoders; ++i) {
    encoders_[i]->begin();
  }
  for (uint8_t i = 0; i < layout_.keys; ++i) {
    keys_[i]->begin();
  }
  for (uint8_t i = 0; i < layout_.toggles; ++i) {
    toggles_[i]->begin();
  }
  for (uint8_t i = 0; i < layout_.analogs; ++i) {
    analogs_[i]->begin();
  }

  uint8_t fast[kFastButtonBytes] = {};
  settings_.begin(kSettingsNamespace, false);
  const uint8_t bytes = layout_.fastButtonBytes();
  if (bytes > 0 && settings_.isKey(kFastButtonsKey) && settings_.getBytesLength(kFastButtonsKey) == bytes) {
    settings_.getBytes(kFastButtonsKey, fast, bytes);
  }
  applyFastButtons(fast);
  portENTER_CRITICAL(&lock_);
  memcpy(fastButtons_, fast, sizeof(fastButtons_));
  portEXIT_CRITICAL(&lock_);

  Serial.printf("anydeck ready: %u keys, %u encoders, %u toggle switches, %u analog", layout_.keys,
                layout_.encoders, layout_.toggles, layout_.analogs);
  for (uint8_t i = 0; i < displayCount_; ++i) {
    Serial.printf(", %dx%d display", displays_[i]->width(), displays_[i]->height());
  }
  if (leds_.groups() + leds_.matrices() + leds_.lamps() > 0) {
    Serial.printf(", %u LED groups, %u LED matrices, %u lamps", leds_.groups(), leds_.matrices(), leds_.lamps());
  }
  Serial.println();
}

void Device::beginDisplays() {
  // The first colour display that wants the boot screen gets it; the others
  // show their own screens meanwhile. Every feed holds the PC's pictures
  // until the boot screen ends, so all of them change at once. The waiting
  // screen goes on the first colour display: an OLED is too small for it.
  for (uint8_t i = 0; i < displayCount_; ++i) {
    if (!displays_[i]->oneBit()) {
      if (!displays_[i]->ownScreenChosen_) {
        displays_[i]->ownScreen_ = waitingScreen_;
      }
      break;
    }
  }
  uint16_t fadeMs = 0;
  for (uint8_t i = 0; i < displayCount_; ++i) {
    Display& display = *displays_[i];
    const DisplayConfig& config = display.config();
    display.brightnessAwake_ = config.brightness;
    if (!display.begin()) {
      Serial.printf("display %u: could not start - no bus left for its pins, or no OLED answering\n", i);
      continue;
    }
    // Colour displays take pieces, OLEDs painted pictures.
    detail::Feed* feed = display.oneBit() ? static_cast<detail::Feed*>(new (std::nothrow) detail::PaintedFeed)
                                          : new (std::nothrow) detail::DisplayFeed;
    if (feed == nullptr || !feed->begin(display)) {
      Serial.printf("display %u: no memory for its pictures - the PC cannot draw on it\n", i);
    }
    display.feed_ = feed;  // from now on the USB task hands it packets
    // The boot screen fades its logo in itself, on a ground that is nearly
    // black: the light can come up at once.
    if (bootDisplay_ == nullptr && config.bootScreen && !display.oneBit() && boot_ != nullptr &&
        boot_->begin(display)) {
      bootDisplay_ = &display;
      display.setBrightness(config.brightness);
      continue;
    }
    showOwnScreen(display);
    if (display.dimmable() && config.fadeInMs > fadeMs) {
      fadeMs = config.fadeInMs;
    }
  }
  for (uint8_t i = 0; i < displayCount_; ++i) {
    if (displays_[i]->feed_ != nullptr) {
      displays_[i]->feed_->setHeld(bootDisplay_ != nullptr);
    }
  }

  // The others fade in together, each over its own fadeInMs.
  constexpr uint8_t kSteps = 32;
  for (uint8_t step = 1; step <= kSteps; ++step) {
    const uint32_t at = static_cast<uint32_t>(fadeMs) * step / kSteps;
    for (uint8_t i = 0; i < displayCount_; ++i) {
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

void Device::showOwnScreen(Display& display) {
  if (display.ownScreen_ != nullptr) {
    display.ownScreen_->begin(display);
  } else {
    display.gfx().fillScreen(static_cast<uint16_t>(0));
  }
}

// --- loop() --------------------------------------------------------------------

uint32_t Device::displayMilliamps() const {
  uint32_t milliamps = 0;
  for (uint8_t i = 0; i < displayCount_; ++i) {
    milliamps += displays_[i]->milliamps();
  }
  return milliamps;
}

void Device::loop() {
  using Event = detail::DebouncedInput::Event;
  bool activity = false;

  for (uint8_t i = 0; i < layout_.encoders; ++i) {
    RotaryEncoder& encoder = *encoders_[i];
    // Every detent on its own, so a consumer that counts detents sees the
    // same number however long the loop was busy.
    const int32_t steps = encoder.takeSteps();
    const int8_t direction = steps > 0 ? 1 : -1;
    for (int32_t n = steps > 0 ? steps : -steps; n > 0; --n) {
      encoder.step(direction);
      pendingRotation_[i] += direction;
      activity = true;
      for (uint8_t d = 0; d < displayCount_; ++d) {
        if (displays_[d]->ownScreen_ != nullptr) {
          displays_[d]->ownScreen_->onEncoderTurn(i, direction, encoder.position());
        }
      }
    }
    const Event event = encoder.updateButton();
    if (event != Event::kNone) {
      activity = true;
      for (uint8_t d = 0; d < displayCount_; ++d) {
        if (displays_[d]->ownScreen_ != nullptr) {
          displays_[d]->ownScreen_->onEncoderButton(i, event == Event::kPressed);
        }
      }
    }
  }
  for (uint8_t i = 0; i < layout_.keys; ++i) {
    const Event event = keys_[i]->update();
    if (event != Event::kNone) {
      activity = true;
      for (uint8_t d = 0; d < displayCount_; ++d) {
        if (displays_[d]->ownScreen_ != nullptr) {
          displays_[d]->ownScreen_->onKey(i, event == Event::kPressed);
        }
      }
    }
  }
  for (uint8_t i = 0; i < layout_.toggles; ++i) {
    activity = toggles_[i]->update() != Event::kNone || activity;
  }
  for (uint8_t i = 0; i < layout_.analogs; ++i) {
    activity = analogs_[i]->update() || activity;
  }

  for (uint8_t i = 0; i < displayCount_; ++i) {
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
      lastActivityMs_ = millis();
    }
    applyPcBrightness(display);
  }
  if (bootDisplay_ != nullptr) {
    updateBoot();
  }
  for (uint8_t i = 0; i < displayCount_; ++i) {
    Display& display = *displays_[i];
    if (!display.begun_ || display.feed_ == nullptr) {
      continue;
    }
    const bool pcPicture = display.feed_->update();
    display.ownScreenShown_ = &display != bootDisplay_ && !pcPicture;
    if (display.ownScreenShown_ && display.ownScreen_ != nullptr && power_ == Power::kAwake && !display.asleep_) {
      display.ownScreen_->update();
    }
  }

  updatePower(activity);
  leds_.update(power_ == Power::kSuspended, displayMilliamps());

  report();
  reportPower();
  // Not while the computer sleeps: the serial port cannot drain then, and a
  // write would wait for it.
  if (serialReport_ && power_ != Power::kSuspended) {
    reportOverSerial();
  }

  uint8_t fast[kFastButtonBytes];
  portENTER_CRITICAL(&lock_);
  const bool changed = fastChanged_;
  fastChanged_ = false;
  memcpy(fast, fastButtons_, sizeof(fast));
  portEXIT_CRITICAL(&lock_);
  if (changed) {
    applyFastButtons(fast);
    storeFastButtons(fast);
  }

  if (power_ == Power::kSuspended) {
    // Nothing to report and nothing to draw: the loop only looks at the inputs
    // now and then, and the processor waits for an interrupt in between.
    delay(kSuspendedPassMs);
  }
}

// --- sleep -----------------------------------------------------------------------

void Device::applyPcBrightness(Display& display) {
  const int16_t brightness = display.feed_->takeBrightness();
  if (brightness < 0) {
    return;
  }
  // The PC decides about a display it set: asleep, the value waits for the
  // wake; awake, it takes effect - 0 putting the panel to sleep as well.
  display.brightnessAwake_ = static_cast<uint8_t>(brightness);
  if (power_ == Power::kAwake && !display.asleep_) {
    display.setBrightness(display.brightnessAwake_);
  }
}

void Device::updatePower(bool activity) {
  const uint32_t now = millis();
  if (activity) {
    lastActivityMs_ = now;
  }

  // The computer has suspended the bus: it sleeps, or it is off with the port
  // still powered. TinyUSB only says so once the computer had addressed the
  // device, so a power bank does not count.
  if (tud_suspended()) {
    if (power_ != Power::kSuspended) {
      for (uint8_t i = 0; i < displayCount_; ++i) {
        displays_[i]->setBrightness(0);
      }
      // Not below 80 MHz: lower, the processor runs off the crystal, and the
      // PLL the USB peripheral needs to see the computer wake may stop.
      setCpuFrequencyMhz(kSuspendedCpuMhz);
      power_ = Power::kSuspended;
    }
    if (activity && identity_.canWakeComputer) {
      tud_remote_wakeup();  // does nothing unless the computer allowed it
    }
    return;
  }

  if (power_ == Power::kSuspended) {
    setCpuFrequencyMhz(cpuMhzAwake_);
    // What was turned to wake the computer is not an action.
    memset(pendingRotation_, 0, sizeof(pendingRotation_));
    lastActivityMs_ = now;
    power_ = Power::kAwake;
    for (uint8_t i = 0; i < displayCount_; ++i) {
      Display& display = *displays_[i];
      display.asleep_ = false;
      if (display.begun_) {
        display.setBrightness(display.brightnessAwake_);
      }
    }
    return;
  }

  // Each display on its own: asleep after its sleepAfterMs on the own screen,
  // awake again with the next key or turn, or the PC drawing on it.
  for (uint8_t i = 0; i < displayCount_; ++i) {
    Display& display = *displays_[i];
    const uint32_t sleepAfter = display.config().sleepAfterMs;
    if (display.asleep_ && (activity || !display.ownScreenShown_)) {
      display.asleep_ = false;
      display.setBrightness(display.brightnessAwake_);
    } else if (!display.asleep_ && sleepAfter > 0 && display.ownScreenShown_ && now - lastActivityMs_ >= sleepAfter) {
      display.asleep_ = true;
      display.setBrightness(0);
    }
  }
}

// --- the boot screen ---------------------------------------------------------------

void Device::updateBoot() {
  boot_->update();
  if (!boot_->animationDone()) {
    return;
  }
  // The PC's first picture ends it, on any display, and every display shows
  // its whole at once. So does no computer at all - a power bank - or one
  // that sends nothing: anydeck is not running there.
  bool picture = false;
  for (uint8_t i = 0; i < displayCount_; ++i) {
    picture = picture || (displays_[i]->feed_ != nullptr && displays_[i]->feed_->hasPicture());
  }
  if (picture || !tud_mounted() || boot_->waitingMs() >= kBootWaitMs) {
    endBoot();
  }
}

void Device::endBoot() {
  Display& display = *bootDisplay_;
  bootDisplay_ = nullptr;
  boot_->end();
  for (uint8_t i = 0; i < displayCount_; ++i) {
    if (displays_[i]->feed_ != nullptr) {
      displays_[i]->feed_->setHeld(false);
    }
  }
  if (display.feed_ == nullptr || !display.feed_->hasPicture()) {
    showOwnScreen(display);
  }
  lastActivityMs_ = millis();
}

// --- report 0x01 ---------------------------------------------------------------

void Device::currentState(uint8_t* buffer) const {
  memset(buffer, 0, layout_.inputLength());
  for (uint8_t i = 0; i < layout_.keys; ++i) {
    if (keys_[i]->isPressed()) {
      buffer[layout_.keysOffset() + i / 8] |= static_cast<uint8_t>(1u << (i % 8));
    }
  }
  for (uint8_t i = 0; i < layout_.encoders; ++i) {
    // The click's byte; the turn follows it and stays 0 here.
    if (layout_.encoderHasButton[i] && encoders_[i]->isButtonPressed()) {
      buffer[layout_.encoderOffset(i)] = 1;
    }
  }
  for (uint8_t i = 0; i < layout_.toggles; ++i) {
    if (toggles_[i]->isPressed()) {
      buffer[layout_.togglesOffset() + i / 8] |= static_cast<uint8_t>(1u << (i % 8));
    }
  }
  for (uint8_t i = 0; i < layout_.analogs; ++i) {
    buffer[layout_.analogOffset(i)] = analogs_[i]->value();
  }
}

void Device::report() {
  const uint8_t length = layout_.inputLength();
  if (length == 0) {
    return;
  }
  uint8_t state[63];
  currentState(state);

  bool turning = false;
  for (uint8_t i = 0; i < layout_.encoders; ++i) {
    turning = turning || pendingRotation_[i] != 0;
  }
  const bool changed = !everSent_ || turning || memcmp(state, sent_, length) != 0;
#if ANYDECK_USB_STRESS
  // A report every 10 ms whether anything changed or not, to check that
  // reports and display packets at the same time keep the device on the bus.
  // Arduino core 2.0.17's USB driver lost it within 0.5 to 10 s of this.
  (void)changed;
  static uint32_t lastStressMs = 0;
  if (millis() - lastStressMs < 10 || !hid_.ready()) {
    return;
  }
  lastStressMs = millis();
#else
  if (!changed || !hid_.ready()) {
    return;
  }
#endif

  // One report carries at most a full byte of rotation per encoder. Anything
  // beyond that stays in the accumulator and goes out with the next report
  // rather than being clipped, which keeps a fast spin accurate.
  uint8_t payload[63];
  memcpy(payload, state, length);
  int16_t rotation[kMaxEncoders] = {};
  for (uint8_t i = 0; i < layout_.encoders; ++i) {
    rotation[i] = constrain(pendingRotation_[i], -127, 127);
    const uint8_t at = layout_.encoderOffset(i) + (layout_.encoderHasButton[i] ? 1 : 0);
    payload[at] = static_cast<uint8_t>(static_cast<int8_t>(rotation[i]));
  }

  // Queued is sent. tud_hid_n_report() hands the report to the endpoint and
  // returns at once; it fails only when the endpoint is still busy or the host
  // is not listening, and then nothing went out. USBHID::SendReport() wraps the
  // same call in a wait for the host to collect the report, and answers false
  // when that wait runs out - with the report already on its way. Kept and sent
  // again, the same rotation arrived twice. Not waiting also means a slow host
  // can no longer hold the loop for 100 ms.
  if (!tud_hid_n_report(0, kReportInput, payload, length)) {
    return;  // nothing went out; keep the state and try again next pass
  }

  for (uint8_t i = 0; i < layout_.encoders; ++i) {
    pendingRotation_[i] -= rotation[i];
  }
  memcpy(sent_, state, length);
  everSent_ = true;
}

// --- the USB task ----------------------------------------------------------------

uint16_t Device::_onGetDescriptor(uint8_t* buffer) {
  memcpy(buffer, descriptor_, descriptorLength_);
  return descriptorLength_;
}

uint16_t Device::_onGetFeature(uint8_t reportId, uint8_t* buffer, uint16_t length) {
  // The core hands every GET_REPORT here, whatever its type - so this also
  // answers a host asking for the input report, which is how a program that
  // opens the device late learns where everything stands. Asking is not
  // turning: the rotation is 0, and what is pending still goes out with the
  // next report.
  if (reportId == kReportInput) {
    const uint8_t inputLength = layout_.inputLength();
    if (inputLength == 0 || length < inputLength) {
      return 0;
    }
    currentState(buffer);
    return inputLength;
  }
  if (reportId == kReportFastButtons) {
    const uint8_t bytes = layout_.fastButtonBytes();
    if (bytes == 0 || length < bytes) {
      return 0;
    }
    portENTER_CRITICAL(&lock_);
    memcpy(buffer, fastButtons_, bytes);
    portEXIT_CRITICAL(&lock_);
    return bytes;
  }
  if (reportId == kReportCapabilities) {
    return capabilities(buffer, length);
  }
  if (reportId == kReportPower) {
    return leds_.powerReport(buffer, length);
  }
  return 0;
}

uint16_t Device::capabilities(uint8_t* buffer, uint16_t length) const {
  // Device info, the displays - the device's own first, then the LED matrices
  // - then the LED groups. Built anew for every request: it is small, and the
  // PC reads it once.
  static detail::CapabilityList list;
  list.clear();
  const uint8_t displays = static_cast<uint8_t>(displayCount_ + leds_.matrices());
  const uint8_t info[] = {detail::kProtocolVersion, displays};
  list.add(detail::kEntryDeviceInfo, info, sizeof(info));

  // The room for kept pictures is shared out evenly between the colour
  // displays: an OLED keeps none.
  uint8_t colour = 0;
  for (uint8_t i = 0; i < displayCount_; ++i) {
    colour += displays_[i]->oneBit() ? 0 : 1;
  }
  const uint16_t keep = colour > 0 ? keepKb() / colour : 0;
  for (uint8_t i = 0; i < displayCount_; ++i) {
    const Display& display = *displays_[i];
    const DisplayConfig& config = display.config();
    detail::DisplayEntry entry;
    entry.width = static_cast<uint16_t>(display.width());
    entry.height = static_cast<uint16_t>(display.height());
    entry.index = i;
    entry.rotation = config.rotation;
    entry.cornerRadius = config.cornerRadius;
    entry.physicalWidthTenthMm = config.physicalWidthTenthMm;
    entry.physicalHeightTenthMm = config.physicalHeightTenthMm;
    const uint8_t dimmable = display.dimmable() ? detail::kFlagDimmable : 0;
    if (display.oneBit()) {
      // Painted in one bit, every field up to the colour of its light.
      entry.pixelFormat = detail::kPixelFormatOneBit;
      entry.flags = static_cast<uint8_t>(detail::kFlagPainted | dimmable);
      entry.light = config.lightColour;
      entry.length = 22;
    } else {
      // Mandatory fields first, then the optional ones in a fixed order, up
      // to the room for kept pictures: what a colour display has always said.
      entry.pixelFormat = detail::kPixelFormatRgb565;
      entry.flags = static_cast<uint8_t>(detail::kFlagPieces | detail::kFlagPacks |
                                         (keep > 0 ? detail::kFlagKeeps : 0) | dimmable);
      entry.keepKb = keep;
      entry.length = 15;
    }
    uint8_t payload[22];
    list.add(detail::kEntryDisplay, payload, detail::writeDisplayEntry(entry, payload));
  }
  leds_.describeMatrices(list);
  leds_.describeGroups(list);
  return list.page(capabilityPage_, buffer, length);
}

void Device::_onSetFeature(uint8_t reportId, const uint8_t* buffer, uint16_t length) {
  // The core hands every SET_REPORT over the control pipe here, output
  // reports included - a host without the OUT endpoint would send the
  // display data this way.
  if (reportId == kReportDisplay || (reportId >= kReportFirstLamp && reportId < kReportFirstLamp + layout_.lamps)) {
    _onOutput(reportId, buffer, length);
    return;
  }
  if (reportId == kReportCapabilities) {
    // Which page the next GET_REPORT answers with (Capabilities.h). One byte;
    // should the host's id still be in front of it, the byte after it.
    if (length >= 2 && buffer[0] == kReportCapabilities) {
      ++buffer;
      --length;
    }
    if (length >= 1 && buffer[0] < detail::kMaxPages) {
      capabilityPage_ = buffer[0];
    }
    return;
  }
  const uint8_t bytes = layout_.fastButtonBytes();
  if (reportId != kReportFastButtons || length == 0 || bytes == 0) {
    return;
  }
  // TinyUSB hands the report over without its id. Should a host's id still be
  // in front of it, the bytes after it are the setting.
  if (length > bytes && buffer[0] == kReportFastButtons) {
    ++buffer;
    --length;
  }
  // Taken at once, so the PC reading it back straight away sees what it set,
  // without the bits of buttons this device does not have. The main loop
  // applies it to the inputs and stores it.
  uint8_t mask[kFastButtonBytes] = {};
  memcpy(mask, buffer, length < bytes ? length : bytes);
  const uint8_t buttons = layout_.buttons();
  if (buttons % 8 != 0) {
    mask[bytes - 1] &= static_cast<uint8_t>((1u << (buttons % 8)) - 1);
  }
  portENTER_CRITICAL(&lock_);
  memcpy(fastButtons_, mask, sizeof(fastButtons_));
  fastChanged_ = true;
  portEXIT_CRITICAL(&lock_);
}

void Device::_onOutput(uint8_t reportId, const uint8_t* buffer, uint16_t length) {
  // Written over the interrupt OUT endpoint, which is what hidapi uses on
  // every system when the interface has one.
  if (reportId == kReportDisplay) {
    receiveDisplayPacket(buffer, length);
    return;
  }
  leds_.receiveLamp(reportId, buffer, length);
}

void Device::receiveDisplayPacket(const uint8_t* packet, uint16_t length) {
  if (length == 0) {
    return;
  }
  switch (packet[0]) {
    case detail::kPacketOwnScreen:
      if (length >= 2 && packet[1] != detail::kEveryDisplay) {
        break;  // names a display, as the rest below
      }
      [[fallthrough]];
    case detail::kPacketShow:
      // For every display and every LED at once.
      for (uint8_t i = 0; i < displayCount_; ++i) {
        detail::Feed* feed = displays_[i]->feed_;
        if (feed != nullptr) {
          feed->receive(packet, length);
        }
      }
      leds_.receive(packet, length);
      return;
    case detail::kPacketLedColours:
    case detail::kPacketLedFill:
    case detail::kPacketPowerLimit:
      leds_.receive(packet, length);
      return;
    case detail::kPacketData:
      // Where the last piece, kept picture or painted rectangle went.
      if (dataTo_ == kDataToLeds) {
        leds_.receive(packet, length);
      } else if (dataTo_ >= 0) {
        detail::Feed* feed = displays_[dataTo_]->feed_;
        if (feed != nullptr) {
          feed->receive(packet, length);
        }
      }
      return;
    default:
      break;
  }
  // The rest names a display: one of the device's own, or an LED matrix.
  if (length < 2) {
    return;
  }
  const uint8_t number = packet[1];
  const bool matrix = leds_.hasDisplay(number);
  const bool own = number < displayCount_;
  if (packet[0] == detail::kPacketPiece || packet[0] == detail::kPacketKeep || packet[0] == detail::kPacketPaint) {
    dataTo_ = matrix ? kDataToLeds : own ? static_cast<int8_t>(number) : kDataNowhere;
  }
  if (matrix) {
    leds_.receive(packet, length);
  } else if (own) {
    detail::Feed* feed = displays_[number]->feed_;
    if (feed != nullptr) {
      feed->receive(packet, length);
    }
  }
}

// --- report 0x12 (main loop) ---------------------------------------------------

void Device::reportPower() {
  uint8_t payload[kPowerReportBytes];
  if (!leds_.powerReportDue(payload) || !hid_.ready()) {
    return;
  }
  // As report 0x01: queued is sent, and a busy endpoint is tried again on the
  // next pass.
  if (tud_hid_n_report(0, kReportPower, payload, sizeof(payload))) {
    leds_.powerReportSent(payload);
  }
}

// --- report 0x11 (main loop) ---------------------------------------------------

void Device::applyFastButtons(const uint8_t* mask) {
  uint8_t n = 0;
  for (uint8_t i = 0; i < layout_.keys; ++i) {
    keys_[i]->setFast(isSet(mask, n++));
  }
  for (uint8_t i = 0; i < layout_.encoders; ++i) {
    if (layout_.encoderHasButton[i]) {
      encoders_[i]->setButtonFast(isSet(mask, n++));
    }
  }
  for (uint8_t i = 0; i < layout_.toggles; ++i) {
    toggles_[i]->setFast(isSet(mask, n++));
  }
}

void Device::storeFastButtons(const uint8_t* mask) {
  const uint8_t bytes = layout_.fastButtonBytes();
  if (bytes > 0) {
    settings_.putBytes(kFastButtonsKey, mask, bytes);
  }
}

// --- the serial report -----------------------------------------------------------

void Device::reportOverSerial() {
  // Nothing goes out while no one listens - CDC needs the host to open the
  // port.
  static bool listening = false;
  static uint32_t lastMs = 0;
  const bool now = static_cast<bool>(Serial);
  if (!now) {
    listening = false;
    return;
  }
  if (listening && millis() - lastMs < 10000) {
    return;
  }
  listening = true;
  lastMs = millis();
  Serial.printf("started because: %s (%d), up %lu s\n", reasonName(startedBecause_),
                static_cast<int>(startedBecause_), static_cast<unsigned long>(millis() / 1000));
  Serial.printf("free: internal %u B (largest %u), PSRAM %u B (largest %u)\n",
                heap_caps_get_free_size(MALLOC_CAP_INTERNAL), heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                heap_caps_get_free_size(MALLOC_CAP_SPIRAM), heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
  Serial.printf("power: %s, %lu MHz\n", power_ == Power::kSuspended ? "computer asleep" : "awake",
                static_cast<unsigned long>(getCpuFrequencyMhz()));
  for (uint8_t i = 0; i < displayCount_; ++i) {
    const Display& display = *displays_[i];
    Serial.printf("display %u: %s, %lu pieces refused for memory, %lu dropped\n", i,
                  !display.begun_ ? "not started" : display.asleep_ ? "asleep" : "awake",
                  static_cast<unsigned long>(display.feed_ != nullptr ? display.feed_->refusedForMemory() : 0),
                  static_cast<unsigned long>(display.feed_ != nullptr ? display.feed_->dropped() : 0));
  }
  leds_.reportOverSerial();
}

}  // namespace anydeck
