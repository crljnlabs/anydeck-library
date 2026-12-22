// An e-paper display: black and white, the picture stays without power.
//
// anydeck paints it finished pictures in one bit, as an OLED's, and knows it
// is an e-paper (capability bytes 16 to 19): it sends a picture no sooner
// than the last refresh can be over, asks for a full refresh with the first
// one and now and then after partial ones, so nothing stays behind. Between
// them the library refreshes only what changed - about half a second,
// without the flicker.
//
//   anydeck::EPaper paper({
//       .panel = anydeck::EPaperPanel::kGdey0213b74,  // WeAct 2.13"
//       .pins = {.clock = 43, .data = 44, .cs = 3, .dc = 2, .reset = 1, .busy = 4},
//   });
//   Anydeck device({...}, paper);
//
// Modules with 8 pins (BUSY RES D/C CS SCL SDA GND VCC - WeAct's) need
// nothing else. Waveshare's newer ones have a 9th, PWR: give it as
// `pins.power`, the library drives it high.
//
// The module needs SPI pins of its own: GxEPD2 drives the bus, and no other
// display may share it. No boot screen, no own screen: while the PC does not
// draw, the glass keeps what it showed last. A refresh holds up the loop -
// keys and knobs are read again after it, the PC's packets keep coming in.
#pragma once

#include "Display.h"
#include "EPaperDriver.h"

namespace anydeck {

struct EPaperConfig {
  EPaperPanel panel = EPaperPanel::kGdey0213b74;
  EPaperPins pins;
  // 0 and 2 portrait, 1 and 3 landscape - for the 2.13" 250 wide. As on
  // DisplayConfig.
  uint8_t rotation = 1;
  // Partial refreshes before anydeck asks for a full one; 0 lets it choose
  // (20).
  uint8_t partialsBeforeFull = 0;
};

class EPaper : public Display {
 public:
  explicit EPaper(const EPaperConfig& config)
      : EPaper(config, detail::makeEPaperDriver(config.panel, config.pins.cs, config.pins.dc, config.pins.reset,
                                                config.pins.busy)) {}

 private:
  EPaper(const EPaperConfig& config, detail::EPaperDriver* driver) : Display(displayConfig(config, driver)) {
    epaper_ = driver;
    epaperPins_ = config.pins;
    partialsBeforeFull_ = config.partialsBeforeFull;
  }

  static DisplayConfig displayConfig(const EPaperConfig& config, const detail::EPaperDriver* driver) {
    DisplayConfig display;
    display.panel = Panel::kEPaper;
    display.width = driver != nullptr ? driver->width() : 1;
    display.height = driver != nullptr ? driver->height() : 1;
    display.pins = {.clock = config.pins.clock, .data = config.pins.data, .dc = config.pins.dc,
                    .cs = config.pins.cs, .reset = config.pins.reset};
    display.rotation = config.rotation;
    if (driver != nullptr) {
      const bool turned = config.rotation % 2 == 1;
      display.physicalWidthTenthMm = turned ? driver->heightTenthMm() : driver->widthTenthMm();
      display.physicalHeightTenthMm = turned ? driver->widthTenthMm() : driver->heightTenthMm();
    }
    display.lightColour = 0xFFFF;  // white paper
    display.bootScreen = false;
    display.brightness = 255;
    display.fadeInMs = 0;
    return display;
  }
};

}  // namespace anydeck
