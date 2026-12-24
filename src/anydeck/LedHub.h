// Everything the device lights: LED groups, LED matrices and lamps, and the
// power they draw. Device hands it what report 0x20 brings for them and the
// lamps' output reports; it lights them from the main loop and keeps them
// within the power the device may draw.

#pragma once

#include <Arduino.h>

#include <atomic>

#include "Capabilities.h"
#include "Lamp.h"
#include "LedMatrix.h"
#include "Leds.h"
#include "Places.h"
#include "PowerBudget.h"
#include "PowerSource.h"

namespace anydeck {
namespace detail {

class LedHub {
 public:
  static constexpr uint8_t kMaxGroups = kMaxLedGroups;
  static constexpr uint8_t kMaxMatrices = kMaxLedMatrices;

  // --- putting the device together (global constructor) ---------------------
  // False when there are too many: the part is left out.
  bool add(LedGroup& group);
  bool add(LedMatrix& matrix);
  bool add(LampBase& lamp);
  bool add(PowerSource& source);

  uint8_t groups() const { return groupCount_; }
  uint8_t matrices() const { return matrixCount_; }
  uint8_t lamps() const { return lampCount_; }
  LampKind lampKind(uint8_t lamp) const { return lamps_[lamp]->kind(); }
  // Groups or matrices: input report 0x12 is declared.
  bool lights() const { return groupCount_ > 0 || matrixCount_ > 0; }

  // The display index of the first matrix: after a display of the device's
  // own, if it has one.
  void setFirstDisplay(uint8_t index) { firstDisplay_ = index; }
  bool hasDisplay(uint8_t index) const { return index >= firstDisplay_ && index < firstDisplay_ + matrixCount_; }

  // Capability entries: a display entry per matrix, a group entry per group.
  void describeMatrices(CapabilityList& list) const;
  void describeGroups(CapabilityList& list) const;

  // --- setup() ----------------------------------------------------------------
  // `brownout`: the chip started after a brownout - said in report 0x12 until
  // anydeck has heard it. `displayMilliamps`: what the displays draw now.
  void begin(bool brownout, uint32_t displayMilliamps);

  // --- the USB task -----------------------------------------------------------
  // A packet of report 0x20 for the LEDs: 0x10, 0x11, 0x12, "show", "own
  // screen", and a matrix's paint, data, clear and brightness.
  void receive(const uint8_t* packet, uint16_t length);
  // A lamp's output report; false if the id is no lamp's.
  bool receiveLamp(uint8_t reportId, const uint8_t* report, uint16_t length);
  // GET_REPORT of input report 0x12: 10 bytes, or 0.
  uint16_t powerReport(uint8_t* out, uint16_t room);

  // --- the main loop -----------------------------------------------------------
  // Lights what changed, dimmed as the power allows; dark while the computer
  // sleeps. `displayMilliamps`: what the displays draw now - the LEDs get
  // less while they are bright.
  void update(bool suspended, uint32_t displayMilliamps);
  // Report 0x12 when it is due: the dimming beginning or ending, its reason,
  // the limits at once; how deep it is and what the LEDs need at most every
  // 500 ms. True and the 10 bytes in `out` if one is due.
  bool powerReportDue(uint8_t* out);
  // The report from powerReportDue() went out.
  void powerReportSent(const uint8_t* sent);

  void reportOverSerial() const;

 private:
  void measure();
  void snapshot();

  LedGroup* groups_[kMaxGroups] = {};
  LedMatrix* matrices_[kMaxMatrices] = {};
  LampBase* lamps_[kMaxLamps] = {};
  uint8_t groupCount_ = 0;
  uint8_t matrixCount_ = 0;
  uint8_t lampCount_ = 0;
  uint8_t firstDisplay_ = 0;
  PowerSource ownSource_;
  PowerSource* source_ = &ownSource_;

  bool begun_ = false;
  bool groupReady_[kMaxGroups] = {};
  bool matrixReady_[kMaxMatrices] = {};

  // USB task only: the matrix data packets go to, after its paint; -1 none.
  int8_t dataMatrix_ = -1;

  // --- handed from the USB task --------------------------------------------
  std::atomic<int32_t> pendingLimit_{-1};
  std::atomic<int16_t> pendingFixed_{-1};  // packet 0x13; -1 none
  std::atomic<bool> heard_{false};          // anydeck sent LED packets
  std::atomic<bool> brownoutAsked_{false};  // a GET_REPORT carried the brownout

  // --- main loop -------------------------------------------------------------
  PowerBudget budget_;
  uint8_t level_ = 255;
  bool groupPending_[kMaxGroups] = {};
  bool matrixPending_[kMaxMatrices] = {};
  bool dark_ = false;  // dark for the computer's sleep
  uint32_t lastMeasureMs_ = 0;
  uint8_t told_[kPowerReportBytes] = {};
  bool everTold_ = false;
  bool brownoutWhenBuilt_ = false;
  uint32_t lastToldMs_ = 0;

  // Report 0x12 as things stand, for GET_REPORT.
  uint8_t snapshot_[kPowerReportBytes] = {};
  portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
};

}  // namespace detail
}  // namespace anydeck
