#include "Device.h"

#include "DisplayHub.h"
#include "Host.h"

#include <USB.h>
#include <atomic>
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

// --- the fast buttons, kept in flash -----------------------------------------
// The setting outlives a power cut and needs no PC to come back.
constexpr const char* kSettingsNamespace = "anydeck";
constexpr const char* kFastButtonsKey = "fast-buttons";

// While the computer sleeps: the processor's speed, and how long the loop
// waits between two looks at the inputs.
constexpr uint32_t kSuspendedCpuMhz = 80;
constexpr uint32_t kSuspendedPassMs = 10;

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
  places_.keys[layout_.keys] = &key.place();
  keys_[layout_.keys++] = &key;
}

void Device::add(RotaryEncoder& encoder) {
  if (layout_.encoders >= kMaxEncoders) {
    ++leftOut_;
    return;
  }
  layout_.encoderHasButton[layout_.encoders] = encoder.hasButton();
  places_.encoders[layout_.encoders] = &encoder.place();
  encoders_[layout_.encoders++] = &encoder;
}

void Device::add(ToggleSwitch& toggle) {
  if (layout_.toggles + layout_.threeWays >= kMaxToggles) {
    ++leftOut_;
    return;
  }
  if (toggle.threePositions()) {
    places_.threeWays[layout_.threeWays] = &toggle.place();
    threeWays_[layout_.threeWays++] = &toggle;
  } else {
    places_.toggles[layout_.toggles] = &toggle.place();
    toggles_[layout_.toggles++] = &toggle;
  }
}

void Device::addAnalog(detail::AnalogInput& analog, const detail::Place& place) {
  if (layout_.analogs >= kMaxAnalogs) {
    ++leftOut_;
    return;
  }
  layout_.analogUsage[layout_.analogs] = analog.usage();
  places_.analogs[layout_.analogs] = &place;
  analogs_[layout_.analogs++] = &analog;
}

void Device::add(Display& display) {
  // Only made here: a sketch that hands the device no display never calls
  // this, and the linker leaves the display code out (Displays.h).
  static detail::DisplayHub hub;
  displays_ = &hub;
  if (!hub.add(display)) {
    ++leftOut_;
    return;
  }
  places_.displays[displayCount_++] = &display.place();
  layout_.display = true;
}

void Device::add(LedGroup& group) {
  const uint8_t index = leds_.groups();
  if (!leds_.add(group)) {
    ++leftOut_;
    return;
  }
  places_.groups[index] = &group.place();
}

void Device::add(LedMatrix& matrix) {
  const uint8_t index = leds_.matrices();
  if (!leds_.add(matrix)) {
    ++leftOut_;
    return;
  }
  places_.matrices[index] = &matrix.place();
}

void Device::add(detail::LampBase& lamp) {
  const uint8_t index = leds_.lamps();
  if (!leds_.add(lamp)) {
    ++leftOut_;
    return;
  }
  places_.lamps[index] = &lamp.place();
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
  uint8_t firmware[detail::kEntryPayloadBytes];
  if (identity_.firmware != nullptr && detail::writeFirmwareEntry(identity_.firmware, firmware, sizeof(firmware)) == 0) {
    Serial.println("anydeck: what the firmware is cannot be reported - not from ANYDECK_FIRMWARE, or too long");
  }

  if (displays_ != nullptr) {
    displays_->begin();
  }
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
  for (uint8_t i = 0; i < layout_.threeWays; ++i) {
    threeWays_[i]->begin();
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
                layout_.encoders, layout_.toggles + layout_.threeWays, layout_.analogs);
  if (layout_.threeWays > 0) {
    Serial.printf(" (%u of the switches with three positions)", layout_.threeWays);
  }
  if (displays_ != nullptr) {
    displays_->printSizes();
  }
  if (leds_.groups() + leds_.matrices() + leds_.lamps() > 0) {
    Serial.printf(", %u LED groups, %u LED matrices, %u lamps", leds_.groups(), leds_.matrices(), leds_.lamps());
  }
  Serial.println();
}

// --- loop() --------------------------------------------------------------------

uint32_t Device::displayMilliamps() const { return displays_ != nullptr ? displays_->milliamps() : 0; }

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
      if (displays_ != nullptr) {
        displays_->onEncoderTurn(i, direction, encoder.position());
      }
    }
    const Event event = encoder.updateButton();
    if (event != Event::kNone) {
      activity = true;
      if (displays_ != nullptr) {
        displays_->onEncoderButton(i, event == Event::kPressed);
      }
    }
  }
  for (uint8_t i = 0; i < layout_.keys; ++i) {
    const Event event = keys_[i]->update();
    if (event != Event::kNone) {
      activity = true;
      if (displays_ != nullptr) {
        displays_->onKey(i, event == Event::kPressed);
      }
    }
  }
  for (uint8_t i = 0; i < layout_.toggles; ++i) {
    activity = toggles_[i]->update() != Event::kNone || activity;
  }
  for (uint8_t i = 0; i < layout_.threeWays; ++i) {
    activity = threeWays_[i]->updatePosition() || activity;
  }
  for (uint8_t i = 0; i < layout_.analogs; ++i) {
    activity = analogs_[i]->update() || activity;
  }

  // Unplugged from the computer's side, or reset by it: anydeck has to open
  // the device anew.
  if (!tud_mounted()) {
    detail::setAnydeckOpened(false);
  }

  // Back on its own screen - asked by the PC, or the boot screen over - counts
  // as activity for going to sleep.
  if (displays_ != nullptr && displays_->update(power_ == Power::kAwake)) {
    lastActivityMs_ = millis();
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
      if (displays_ != nullptr) {
        displays_->suspend();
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
    if (displays_ != nullptr) {
      displays_->resume();
    }
    return;
  }

  // Each display on its own: asleep after its sleepAfterMs on the own screen,
  // awake again with the next key or turn, or the PC drawing on it.
  if (displays_ != nullptr) {
    displays_->sleepWhenIdle(activity, now - lastActivityMs_);
  }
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
  for (uint8_t i = 0; i < layout_.threeWays; ++i) {
    buffer[layout_.threeWaysOffset() + i / 4] |= static_cast<uint8_t>(threeWays_[i]->position() << (2 * (i % 4)));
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
    // anydeck asks this once, when it opens the device to keep it (Host.h).
    detail::setAnydeckOpened(true);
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
  if (displays_ != nullptr) {
    displays_->describe(list);
  }
  leds_.describeMatrices(list);
  leds_.describeGroups(list);
  // Last, so that a device with little to say still has its displays on the
  // first page, where an anydeck that reads only that one looks.
  uint8_t firmware[detail::kEntryPayloadBytes];
  const uint8_t said = detail::writeFirmwareEntry(identity_.firmware, firmware, sizeof(firmware));
  if (said > 0) {
    list.add(detail::kEntryFirmware, firmware, said);
  }
  // After everything else: what a device can go without if it is too much.
  placesLeftOut_ = detail::addPlaces(list, layout_, places_, displayCount_);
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
      if (displays_ != nullptr) {
        displays_->receiveAll(packet, length);
      }
      leds_.receive(packet, length);
      return;
    case detail::kPacketLedColours:
    case detail::kPacketLedFill:
    case detail::kPacketPowerLimit:
    case detail::kPacketLedLevel:
      leds_.receive(packet, length);
      return;
    case detail::kPacketData:
      // Where the last piece, kept picture or painted rectangle went.
      if (dataTo_ == kDataToLeds) {
        leds_.receive(packet, length);
      } else if (dataTo_ >= 0 && displays_ != nullptr) {
        displays_->receive(static_cast<uint8_t>(dataTo_), packet, length);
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
  } else if (own && displays_ != nullptr) {
    displays_->receive(number, packet, length);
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
  for (uint8_t i = 0; i < layout_.threeWays; ++i) {
    threeWays_[i]->setFast(isSet(mask, n++));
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
  Serial.printf("anydeck: %s\n", detail::anydeckOpened() ? "has the device open" : "not seen yet");
  if (placesLeftOut_ > 0) {
    Serial.printf("anydeck: %u places left out - more than the capability report holds\n", placesLeftOut_.load());
  }
  if (displays_ != nullptr) {
    displays_->reportOverSerial();
  }
  leds_.reportOverSerial();
}

// --- whether anydeck has the device open (Host.h) ---------------------------------

namespace detail {

namespace {
std::atomic<bool> gAnydeckOpened{false};
}  // namespace

bool anydeckOpened() { return gAnydeckOpened.load(std::memory_order_relaxed); }

void setAnydeckOpened(bool opened) { gAnydeckOpened.store(opened, std::memory_order_relaxed); }

}  // namespace detail

}  // namespace anydeck
