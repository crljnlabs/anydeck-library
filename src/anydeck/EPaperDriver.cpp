// GxEPD2 behind EPaperDriver - no LovyanGFX in here, see EPaperDriver.h.

#include "EPaperDriver.h"

#include <SPI.h>

#include <GxEPD2_BW.h>
#include <new>

namespace anydeck {
namespace detail {

namespace {

// The visible glass of each, unrotated: pixels (GxEPD2's WIDTH may count a
// few the glass does not show), and tenths of a millimetre from the makers'
// data sheets.
struct Glass {
  uint16_t width;
  uint16_t height;
  uint16_t widthTenthMm;
  uint16_t heightTenthMm;
};

template <typename Panel>
class GxDriver final : public EPaperDriver {
 public:
  GxDriver(int8_t cs, int8_t dc, int8_t reset, int8_t busy, Glass glass)
      : epd_(Panel(cs, dc, reset, busy)), glass_(glass) {}

  bool begin(const EPaperPins& pins, uint8_t spiHost, uint8_t rotation) override {
    if (pins.power >= 0) {
      pinMode(pins.power, OUTPUT);
      digitalWrite(pins.power, HIGH);
      delay(10);
    }
    spi_ = new (std::nothrow) SPIClass(spiHost == 0 ? FSPI : HSPI);
    if (spi_ == nullptr || !spi_->begin(pins.clock, -1, pins.data, pins.cs)) {
      return false;
    }
    epd_.epd2.selectSPI(*spi_, SPISettings(4000000, MSBFIRST, SPI_MODE0));
    // No diagnosis on Serial, the first refresh a full one, the reset pulse
    // GxEPD2 suggests for these modules.
    epd_.init(0, true, 2, false);
    epd_.setRotation(rotation);
    return true;
  }

  void show(const uint8_t* frame, uint16_t width, uint16_t height, bool full) override {
    const uint16_t rowBytes = static_cast<uint16_t>((width + 7) / 8);
    epd_.setFullWindow();
    for (uint16_t y = 0; y < height; ++y) {
      const uint8_t* row = frame + static_cast<uint32_t>(y) * rowBytes;
      for (uint16_t x = 0; x < width; ++x) {
        const bool light = (row[x >> 3] & (0x80 >> (x & 7))) != 0;
        epd_.drawPixel(static_cast<int16_t>(x), static_cast<int16_t>(y), light ? GxEPD_WHITE : GxEPD_BLACK);
      }
    }
    epd_.display(!full && Panel::hasPartialUpdate);
    // The picture stays without power; the panel's charge pump goes off.
    epd_.powerOff();
  }

  uint16_t width() const override { return glass_.width; }
  uint16_t height() const override { return glass_.height; }
  bool partial() const override { return Panel::hasFastPartialUpdate; }
  uint16_t fullMs() const override {
    return static_cast<uint16_t>(Panel::full_refresh_time + Panel::power_on_time + Panel::power_off_time);
  }
  uint16_t partialMs() const override {
    return static_cast<uint16_t>(Panel::partial_refresh_time + Panel::power_on_time + Panel::power_off_time);
  }
  uint16_t widthTenthMm() const override { return glass_.widthTenthMm; }
  uint16_t heightTenthMm() const override { return glass_.heightTenthMm; }

 private:
  GxEPD2_BW<Panel, Panel::HEIGHT> epd_;
  Glass glass_;
  SPIClass* spi_ = nullptr;
};

template <typename Panel>
EPaperDriver* make(int8_t cs, int8_t dc, int8_t reset, int8_t busy, Glass glass) {
  return new (std::nothrow) GxDriver<Panel>(cs, dc, reset, busy, glass);
}

}  // namespace

EPaperDriver* makeEPaperDriver(EPaperPanel panel, int8_t cs, int8_t dc, int8_t reset, int8_t busy) {
  switch (panel) {
    case EPaperPanel::kGdey0213b74:
      return make<GxEPD2_213_GDEY0213B74>(cs, dc, reset, busy, {122, 250, 237, 486});
    case EPaperPanel::kDepg0213bn:
      return make<GxEPD2_213_BN>(cs, dc, reset, busy, {122, 250, 237, 486});
    case EPaperPanel::kGdeh0213b73:
      return make<GxEPD2_213_B73>(cs, dc, reset, busy, {122, 250, 237, 486});
    case EPaperPanel::kGdey029t94:
      return make<GxEPD2_290_GDEY029T94>(cs, dc, reset, busy, {128, 296, 290, 666});
    case EPaperPanel::kGdey0154d67:
      return make<GxEPD2_154_GDEY0154D67>(cs, dc, reset, busy, {200, 200, 272, 272});
    case EPaperPanel::kGdey042t81:
      return make<GxEPD2_420_GDEY042T81>(cs, dc, reset, busy, {400, 300, 846, 632});
  }
  return nullptr;
}

}  // namespace detail
}  // namespace anydeck
