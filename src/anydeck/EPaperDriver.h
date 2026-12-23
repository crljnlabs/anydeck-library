// The e-paper's driver, kept apart from everything that includes LovyanGFX:
// GxEPD2 draws through Adafruit GFX, and the two do not share a translation
// unit. EPaper.h is what a sketch sees; this is how the library reaches
// GxEPD2.
#pragma once

#include <stdint.h>

namespace anydeck {

// The e-paper modules the library drives, by the glass on them - the name
// is printed on the ribbon (GDEY0213B74, DEPG0213BN ...), or in the seller's
// description. All black and white, on SPI with DC and BUSY.
enum class EPaperPanel : uint8_t {
  kGdey0213b74,  // 2.13", 250 x 122, SSD1680 - WeAct's 2.13" module (tested)
  kDepg0213bn,   // 2.13", 250 x 122, SSD1680 - older WeAct and DKE modules
  kGdeh0213b73,  // 2.13", 250 x 122, SSD1675B - Waveshare 2.13" V2
  kGdey029t94,   // 2.9", 296 x 128, SSD1680 - WeAct 2.9"
  kGdey0154d67,  // 1.54", 200 x 200, SSD1681 - WeAct and Waveshare 1.54"
  kGdey042t81,   // 4.2", 400 x 300, SSD1683 - WeAct 4.2"
};

// The pins the module is wired to, by what it calls them.
struct EPaperPins {
  int8_t clock = -1;  // SCL, SCK or CLK
  int8_t data = -1;   // SDA, MOSI or DIN
  int8_t cs = -1;     // CS
  int8_t dc = -1;     // D/C or DC
  int8_t reset = -1;  // RES or RST; -1 when tied to the board's reset
  int8_t busy = -1;   // BUSY: the module says when it is done
  // PWR, on Waveshare's newer modules (9 pins): driven high to power the
  // panel. -1 for the 8-pin modules - WeAct's - that have none.
  int8_t power = -1;
};

namespace detail {

// What the library asks of an e-paper. Made by makeEPaperDriver() for the
// panel given; the sketch never sees it.
class EPaperDriver {
 public:
  virtual ~EPaperDriver() = default;
  // Brings up the SPI host `spiHost` (0: FSPI, 1: HSPI) on the pins, and the
  // panel. Draws nothing: what the glass shows from before stays.
  virtual bool begin(const EPaperPins& pins, uint8_t spiHost, uint8_t rotation) = 0;
  // Writes the one-bit picture (row by row, 8 pixels to a byte, the leftmost
  // in the highest bit, 1 white) at the rotation given to begin(), and
  // refreshes: all of the glass when `full`, else only what changed. Blocks
  // until the panel is done - a partial refresh about half a second.
  virtual void show(const uint8_t* frame, uint16_t width, uint16_t height, bool full) = 0;
  // The glass's pixels, unrotated, as GxEPD2 has them at rotation 0.
  virtual uint16_t width() const = 0;
  virtual uint16_t height() const = 0;
  virtual bool partial() const = 0;
  // How long a refresh takes, power up and down included, ms.
  virtual uint16_t fullMs() const = 0;
  virtual uint16_t partialMs() const = 0;
  // The visible glass, tenths of a millimetre, unrotated.
  virtual uint16_t widthTenthMm() const = 0;
  virtual uint16_t heightTenthMm() const = 0;
};

// Null when there is no memory for it.
//
// The attribute makes the compiler say so where a sketch makes an EPaper, and
// only there: a sketch without one compiles without a word, and its firmware
// has no GxEPD2 in it. The build goes on either way.
__attribute__((warning(
    "this firmware contains GxEPD2, the e-paper driver, which is under the GPL 3. Nothing to do while you keep it to "
    "yourself; before you pass the firmware on, read \"Licenses\" in the anydeck library's README.md")))
EPaperDriver* makeEPaperDriver(EPaperPanel panel, int8_t cs, int8_t dc, int8_t reset, int8_t busy);

}  // namespace detail
}  // namespace anydeck
