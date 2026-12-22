#include "LedHub.h"

namespace anydeck {
namespace detail {

namespace {

// How often the voltage and the current are looked at.
constexpr uint32_t kMeasureMs = 100;
// How far the LEDs are dimmed and what they need are told at most this often
// while the dimming only deepens or eases: both follow the estimate's
// highest, which stays put while an effect runs, but climbs with an effect
// fading in.
constexpr uint32_t kSettledEveryMs = 500;

uint16_t le16(const uint8_t* at) { return static_cast<uint16_t>(at[0] | (at[1] << 8)); }

}  // namespace

// --- putting the device together ------------------------------------------------------

bool LedHub::add(LedGroup& group) {
  if (groupCount_ >= kMaxGroups) {
    return false;
  }
  groups_[groupCount_++] = &group;
  return true;
}

bool LedHub::add(LedMatrix& matrix) {
  if (matrixCount_ >= kMaxMatrices) {
    return false;
  }
  matrices_[matrixCount_++] = &matrix;
  return true;
}

bool LedHub::add(LampBase& lamp) {
  if (lampCount_ >= kMaxLamps) {
    return false;
  }
  lamps_[lampCount_++] = &lamp;
  return true;
}

bool LedHub::add(PowerSource& source) {
  if (source_ != &ownSource_) {
    return false;  // one source
  }
  source_ = &source;
  return true;
}

void LedHub::describeMatrices(CapabilityList& list) const {
  uint8_t payload[22];
  for (uint8_t i = 0; i < matrixCount_; ++i) {
    const DisplayEntry entry = matrices_[i]->entry(static_cast<uint8_t>(firstDisplay_ + i));
    list.add(kEntryDisplay, payload, writeDisplayEntry(entry, payload));
  }
}

void LedHub::describeGroups(CapabilityList& list) const {
  uint8_t payload[kLedGroupEntryBytes];
  for (uint8_t i = 0; i < groupCount_; ++i) {
    list.add(kEntryLedGroup, payload, writeLedGroupEntry(groups_[i]->entry(i), payload));
  }
}

// --- setup() ----------------------------------------------------------------------------

void LedHub::begin(bool brownout, uint32_t displayMilliamps) {
  for (uint8_t i = 0; i < lampCount_; ++i) {
    lamps_[i]->begin();
  }
  for (uint8_t i = 0; i < groupCount_; ++i) {
    groupReady_[i] = groups_[i]->begin();
    if (!groupReady_[i]) {
      Serial.printf("anydeck: LED group %u did not start (pin, memory or no RMT channel left)\n", i);
    }
  }
  for (uint8_t i = 0; i < matrixCount_; ++i) {
    matrixReady_[i] = matrices_[i]->begin();
    if (!matrixReady_[i]) {
      Serial.printf("anydeck: LED matrix %u did not start (pins or memory)\n", i);
    }
  }
  if (lights()) {
    source_->begin();
    budget_.begin(source_->ledMilliamps(displayMilliamps));
    budget_.setBrownout(brownout);
    measure();
  }
  snapshot();
  begun_ = true;
}

// --- the USB task -------------------------------------------------------------------------

void LedHub::receive(const uint8_t* packet, uint16_t length) {
  if (length == 0) {
    return;
  }
  switch (packet[0]) {
    case kPacketLedColours:
    case kPacketLedFill:
      if (length >= 2 && packet[1] < groupCount_) {
        groups_[packet[1]]->receive(packet, length);
      }
      heard_ = true;
      return;
    case kPacketPowerLimit:
      if (length >= 3) {
        pendingLimit_ = le16(packet + 1);
      }
      heard_ = true;
      return;
    case kPacketLedLevel:
      if (length >= 2) {
        pendingFixed_ = packet[1];
      }
      heard_ = true;
      return;
    case kPacketShow:
      for (uint8_t i = 0; i < groupCount_; ++i) {
        groups_[i]->show();
      }
      for (uint8_t i = 0; i < matrixCount_; ++i) {
        matrices_[i]->show();
      }
      return;
    case kPacketOwnScreen:
      // The LEDs are the device's again: dark. One matrix when the packet
      // names it, otherwise all of them.
      if (length >= 2 && packet[1] != kEveryDisplay) {
        if (hasDisplay(packet[1])) {
          const int8_t matrix = static_cast<int8_t>(packet[1] - firstDisplay_);
          matrices_[matrix]->dark();
          if (dataMatrix_ == matrix) {
            dataMatrix_ = -1;
          }
        }
        return;
      }
      for (uint8_t i = 0; i < groupCount_; ++i) {
        groups_[i]->dark();
      }
      for (uint8_t i = 0; i < matrixCount_; ++i) {
        matrices_[i]->dark();
      }
      dataMatrix_ = -1;
      return;
    case kPacketData:
      if (dataMatrix_ >= 0) {
        matrices_[dataMatrix_]->receive(packet, length);
      }
      return;
    default:
      break;
  }
  // The rest names a display.
  if (length < 2 || !hasDisplay(packet[1])) {
    return;
  }
  const uint8_t matrix = static_cast<uint8_t>(packet[1] - firstDisplay_);
  if (packet[0] == kPacketPaint || packet[0] == kPacketPiece || packet[0] == kPacketKeep) {
    // Data follows, for this matrix - pieces it does not take, so nothing.
    dataMatrix_ = packet[0] == kPacketPaint ? static_cast<int8_t>(matrix) : -1;
    heard_ = true;
  }
  matrices_[matrix]->receive(packet, length);
}

bool LedHub::receiveLamp(uint8_t reportId, const uint8_t* report, uint16_t length) {
  if (reportId < kReportFirstLamp || reportId >= kReportFirstLamp + lampCount_) {
    return false;
  }
  lamps_[reportId - kReportFirstLamp]->receive(report, length);
  return true;
}

uint16_t LedHub::powerReport(uint8_t* out, uint16_t room) {
  if (!lights() || room < kPowerReportBytes) {
    return 0;
  }
  portENTER_CRITICAL(&lock_);
  memcpy(out, snapshot_, kPowerReportBytes);
  portEXIT_CRITICAL(&lock_);
  if (out[1] & kReasonBrownout) {
    brownoutAsked_ = true;
  }
  return kPowerReportBytes;
}

// --- the main loop ------------------------------------------------------------------------

void LedHub::measure() {
  const PowerConfig& config = source_->config();
  budget_.measure(source_->readMilliamps(), source_->readMillivolts(), config.lowMillivolts);
}

void LedHub::snapshot() {
  uint8_t report[kPowerReportBytes] = {};
  if (lights()) {
    budget_.write(report);
  }
  portENTER_CRITICAL(&lock_);
  memcpy(snapshot_, report, sizeof(report));
  portEXIT_CRITICAL(&lock_);
}

void LedHub::update(bool suspended, uint32_t displayMilliamps) {
  if (!begun_) {
    return;
  }
  const int32_t limit = pendingLimit_.exchange(-1);
  if (limit >= 0) {
    budget_.setLimit(static_cast<uint16_t>(limit));
  }
  const int16_t fixed = pendingFixed_.exchange(-1);
  if (fixed >= 0) {
    budget_.setFixed(static_cast<uint8_t>(fixed));
  }
  if (lights()) {
    budget_.setOwn(source_->ledMilliamps(displayMilliamps));
  }

  // The computer sleeps: USB allows next to no current now. Everything dark
  // until it wakes, then lit again as it was.
  if (suspended) {
    if (!dark_) {
      bool done = true;
      for (uint8_t i = 0; i < groupCount_; ++i) {
        done = groups_[i]->lightDark() && done;
      }
      for (uint8_t i = 0; i < matrixCount_; ++i) {
        done = matrices_[i]->lightDark() && done;
      }
      for (uint8_t i = 0; i < lampCount_; ++i) {
        lamps_[i]->lightOff();
      }
      dark_ = done;  // a chain still busy: tried again next pass
    }
    return;
  }
  bool all = false;
  if (dark_) {
    dark_ = false;
    all = true;
    for (uint8_t i = 0; i < lampCount_; ++i) {
      lamps_[i]->lightAgain();
    }
  }

  uint8_t values[3];
  for (uint8_t i = 0; i < lampCount_; ++i) {
    if (lamps_[i]->take(values)) {
      lamps_[i]->apply(values);
    }
  }
  if (!lights()) {
    return;
  }

  uint32_t estimate = 0;
  for (uint8_t i = 0; i < groupCount_; ++i) {
    groupPending_[i] = groups_[i]->take() || groupPending_[i];
    estimate += groups_[i]->milliamps();
  }
  for (uint8_t i = 0; i < matrixCount_; ++i) {
    const int16_t brightness = matrices_[i]->takeBrightness();
    if (brightness >= 0 && matrixReady_[i]) {
      matrices_[i]->setBrightness(static_cast<uint8_t>(brightness));
    }
    matrixPending_[i] = matrices_[i]->take() || matrixPending_[i];
    estimate += matrices_[i]->milliamps();
  }
  budget_.setEstimate(estimate, millis());
  if (source_->measuresVoltage() || source_->measuresCurrent()) {
    const uint32_t now = millis();
    if (now - lastMeasureMs_ >= kMeasureMs) {
      lastMeasureMs_ = now;
      measure();
    }
  }

  // A new level dims every LED anew, not only those that changed.
  const uint8_t level = budget_.level();
  if (level != level_) {
    level_ = level;
    all = true;
  }
  for (uint8_t i = 0; i < groupCount_; ++i) {
    // Dimmed LEDs are lit again and again, dithered: see Ws2812Chain.
    if (groupPending_[i] || all || groups_[i]->dithers()) {
      groupPending_[i] = !groups_[i]->light(level_);
    }
  }
  for (uint8_t i = 0; i < matrixCount_; ++i) {
    if (matrixPending_[i] || all) {
      matrixPending_[i] = !matrices_[i]->light(level_);
    }
  }

  // The brownout is said until anydeck has heard it: in a report sent after
  // anydeck spoke to the LEDs, or in an answer to GET_REPORT.
  if (budget_.brownout() && (brownoutAsked_ || (brownoutWhenBuilt_ && everTold_ && (told_[1] & kReasonBrownout)))) {
    budget_.setBrownout(false);
  }
  snapshot();
}

bool LedHub::powerReportDue(uint8_t* out) {
  if (!begun_ || !lights()) {
    return false;
  }
  budget_.write(out);
  // At once: the dimming begins or ends, its reason, the limit or the own
  // share changes. The rest - how deep, what is needed - when it settles.
  const bool dimmedNow = out[0] < 255;
  const bool dimmedTold = told_[0] < 255;
  const bool firm = !everTold_ || dimmedNow != dimmedTold || out[1] != told_[1] || memcmp(out + 4, told_ + 4, 4) != 0;
  const bool settled = memcmp(out, told_, 4) != 0 && millis() - lastToldMs_ >= kSettledEveryMs;
  return firm || settled;
}

void LedHub::powerReportSent(const uint8_t* sent) {
  memcpy(told_, sent, kPowerReportBytes);
  everTold_ = true;
  lastToldMs_ = millis();
  // Only a report that went out after anydeck spoke to the LEDs reaches it
  // for sure: before that, anydeck may not have had the device open yet.
  brownoutWhenBuilt_ = heard_;
}

void LedHub::reportOverSerial() const {
  if (!lights() && lampCount_ == 0) {
    return;
  }
  uint8_t report[kPowerReportBytes] = {};
  if (lights()) {
    budget_.write(report);
  }
  Serial.printf("leds: %u groups, %u matrices, %u lamps", groupCount_, matrixCount_, lampCount_);
  if (lights()) {
    Serial.printf("; level %u, need %u mA, limit %u mA (own %u mA), reasons 0x%02X", report[0], le16(report + 2),
                  le16(report + 4), le16(report + 6), report[1]);
    if (le16(report + 8) > 0) {
      Serial.printf(", %u mV", le16(report + 8));
    }
    if (source_->measuresCurrent()) {
      Serial.printf(", INA219 at 0x%02X", source_->ina219Address());
    }
  }
  Serial.println();
}

}  // namespace detail
}  // namespace anydeck
