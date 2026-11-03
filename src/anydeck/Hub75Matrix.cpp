#include "Hub75Matrix.h"

#ifdef ANYDECK_HAS_HUB75

namespace anydeck {

namespace {

MatrixDescription hub75Description(const Hub75Config& config) {
  MatrixDescription description;
  description.width = static_cast<uint16_t>(config.panelWidth * config.chain);
  description.height = config.panelHeight;
  description.pixelFormat = detail::kPixelFormatRgb565;
  description.dimmable = true;
  description.physicalWidthTenthMm = static_cast<uint16_t>(description.width * config.pitchTenthMm);
  description.physicalHeightTenthMm = static_cast<uint16_t>(description.height * config.pitchTenthMm);
  return description;
}

void pin(int8_t& into, int8_t given) {
  if (given >= 0) {
    into = given;
  }
}

uint8_t expand5(uint16_t value) { return static_cast<uint8_t>((value << 3) | (value >> 2)); }
uint8_t expand6(uint16_t value) { return static_cast<uint8_t>((value << 2) | (value >> 4)); }

}  // namespace

Hub75Matrix::Hub75Matrix(const Hub75Config& config) : LedMatrix(hub75Description(config)), config_(config) {}

bool Hub75Matrix::beginPanel() {
  HUB75_I2S_CFG settings(config_.panelWidth, config_.panelHeight, config_.chain);
  pin(settings.gpio.r1, config_.r1);
  pin(settings.gpio.g1, config_.g1);
  pin(settings.gpio.b1, config_.b1);
  pin(settings.gpio.r2, config_.r2);
  pin(settings.gpio.g2, config_.g2);
  pin(settings.gpio.b2, config_.b2);
  pin(settings.gpio.a, config_.a);
  pin(settings.gpio.b, config_.b);
  pin(settings.gpio.c, config_.c);
  pin(settings.gpio.d, config_.d);
  pin(settings.gpio.e, config_.e);
  pin(settings.gpio.lat, config_.lat);
  pin(settings.gpio.oe, config_.oe);
  pin(settings.gpio.clk, config_.clk);
  panel_ = new MatrixPanel_I2S_DMA(settings);
  if (!panel_->begin()) {
    delete panel_;
    panel_ = nullptr;
    return false;
  }
  panel_->setBrightness8(config_.brightness);
  panel_->clearScreen();
  return true;
}

bool Hub75Matrix::drawPanel(const uint8_t* frame, uint8_t level) {
  if (panel_ == nullptr) {
    return true;
  }
  const uint16_t across = width();
  for (uint16_t y = 0; y < height(); ++y) {
    for (uint16_t x = 0; x < across; ++x) {
      const uint16_t pixel = detail::PaintedPicture::colour(frame, across, x, y);
      uint8_t red = expand5(pixel >> 11), green = expand6((pixel >> 5) & 0x3F), blue = expand5(pixel & 0x1F);
      if (level < 255) {
        red = static_cast<uint8_t>(red * level / 255);
        green = static_cast<uint8_t>(green * level / 255);
        blue = static_cast<uint8_t>(blue * level / 255);
      }
      panel_->drawPixelRGB888(x, y, red, green, blue);
    }
  }
  return true;
}

void Hub75Matrix::setPanelBrightness(uint8_t brightness) {
  if (panel_ != nullptr) {
    panel_->setBrightness8(brightness);
  }
}

}  // namespace anydeck

#endif
