#include "LedMatrix.h"

#include "PowerBudget.h"

#include <esp_heap_caps.h>

namespace anydeck {

namespace {

// Picture buffers: PSRAM first, they are only copied and read.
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

// MAX7219 registers.
constexpr uint8_t kRegDigit0 = 0x01;
constexpr uint8_t kRegDecodeMode = 0x09;
constexpr uint8_t kRegIntensity = 0x0A;
constexpr uint8_t kRegScanLimit = 0x0B;
constexpr uint8_t kRegShutdown = 0x0C;
constexpr uint8_t kRegDisplayTest = 0x0F;

detail::Max7219Wiring wiringOf(Max7219Module module) {
  // MD_MAX72XX's module types: PAROLA DR1CR1RR0, GENERIC DR0CR1RR1,
  // ICSTATION DR1CR1RR1, FC16 DR1CR0RR0.
  switch (module) {
    case Max7219Module::kParola: return {true, true, false};
    case Max7219Module::kGeneric: return {false, true, true};
    case Max7219Module::kIcStation: return {true, true, true};
    default: return {true, false, false};
  }
}

uint8_t expand5(uint16_t value) { return static_cast<uint8_t>((value << 3) | (value >> 2)); }
uint8_t expand6(uint16_t value) { return static_cast<uint8_t>((value << 2) | (value >> 4)); }

MatrixDescription max7219Description(const Max7219Config& config) {
  const uint16_t across = static_cast<uint16_t>(8 * config.modules);
  const bool upright = config.rotation % 2 == 1;
  MatrixDescription description;
  description.width = upright ? 8 : across;
  description.height = upright ? across : 8;
  description.pixelFormat = detail::kPixelFormatOneBit;
  description.dimmable = true;
  description.rotation = config.rotation % 4;
  description.physicalWidthTenthMm = static_cast<uint16_t>(description.width * config.pitchTenthMm);
  description.physicalHeightTenthMm = static_cast<uint16_t>(description.height * config.pitchTenthMm);
  description.lightColour = config.lightColour;
  return description;
}

MatrixDescription ws2812Description(const Ws2812MatrixConfig& config) {
  MatrixDescription description;
  description.width = config.width;
  description.height = config.height;
  description.pixelFormat = detail::kPixelFormatRgb565;
  description.physicalWidthTenthMm = static_cast<uint16_t>(config.width * config.pitchTenthMm);
  description.physicalHeightTenthMm = static_cast<uint16_t>(config.height * config.pitchTenthMm);
  return description;
}

}  // namespace

// --- LedMatrix -----------------------------------------------------------------------

detail::DisplayEntry LedMatrix::entry(uint8_t index) const {
  detail::DisplayEntry entry;
  entry.width = description_.width;
  entry.height = description_.height;
  entry.pixelFormat = description_.pixelFormat;
  entry.index = index;
  entry.rotation = description_.rotation;
  entry.physicalWidthTenthMm = description_.physicalWidthTenthMm;
  entry.physicalHeightTenthMm = description_.physicalHeightTenthMm;
  entry.flags = static_cast<uint8_t>(detail::kFlagPainted | (description_.dimmable ? detail::kFlagDimmable : 0));
  entry.shape = detail::kShapeLedDots;
  entry.light = description_.lightColour;
  entry.length = 22;
  return entry;
}

bool LedMatrix::begin() {
  const uint32_t bytes =
      detail::PaintedPicture::frameBytes(description_.width, description_.height, description_.pixelFormat);
  auto* memory = static_cast<uint8_t*>(bigAlloc(bytes * 5));
  if (memory == nullptr) {
    return false;
  }
  if (!beginPanel()) {
    free(memory);
    return false;
  }
  lit_ = memory + bytes * 3;
  dark_ = memory + bytes * 4;
  portENTER_CRITICAL(&lock_);
  picture_.begin(description_.width, description_.height, description_.pixelFormat, memory, memory + bytes,
                 memory + bytes * 2);
  ready_ = true;
  portEXIT_CRITICAL(&lock_);
  drawPanel(dark_, 255);
  return true;
}

void LedMatrix::receive(const uint8_t* packet, uint16_t length) {
  if (length >= 3 && packet[0] == detail::kPacketBrightness) {
    portENTER_CRITICAL(&lock_);
    brightnessPending_ = packet[2];
    portEXIT_CRITICAL(&lock_);
    return;
  }
  portENTER_CRITICAL(&lock_);
  picture_.receive(packet, length);
  portEXIT_CRITICAL(&lock_);
}

void LedMatrix::show() {
  portENTER_CRITICAL(&lock_);
  fresh_ = picture_.show() || fresh_;
  portEXIT_CRITICAL(&lock_);
}

void LedMatrix::dark() {
  portENTER_CRITICAL(&lock_);
  picture_.dark();
  fresh_ = true;
  portEXIT_CRITICAL(&lock_);
}

bool LedMatrix::take() {
  if (!ready_) {
    return false;
  }
  const uint32_t bytes =
      detail::PaintedPicture::frameBytes(description_.width, description_.height, description_.pixelFormat);
  portENTER_CRITICAL(&lock_);
  const bool fresh = fresh_;
  if (fresh) {
    memcpy(lit_, picture_.shown(), bytes);
    fresh_ = false;
  }
  portEXIT_CRITICAL(&lock_);
  if (fresh) {
    milliamps_ = milliampsFor(lit_);
  }
  return fresh;
}

bool LedMatrix::light(uint8_t level) { return !ready_ || drawPanel(lit_, level); }

bool LedMatrix::lightDark() { return !ready_ || drawPanel(dark_, 255); }

void LedMatrix::setBrightness(uint8_t brightness) {
  setPanelBrightness(brightness);
  milliamps_ = lit_ != nullptr ? milliampsFor(lit_) : 0;
}

int16_t LedMatrix::takeBrightness() {
  portENTER_CRITICAL(&lock_);
  const int16_t brightness = brightnessPending_;
  brightnessPending_ = -1;
  portEXIT_CRITICAL(&lock_);
  return brightness;
}

// --- MAX7219 -------------------------------------------------------------------------

Max7219Matrix::Max7219Matrix(const Max7219Config& config)
    : LedMatrix(max7219Description(config)), config_(config), wiring_(wiringOf(config.module)) {
  if (config_.modules > kMaxModules) {
    config_.modules = kMaxModules;
  }
}

bool Max7219Matrix::beginPanel() {
  if (config_.dataPin < 0 || config_.clockPin < 0 || config_.csPin < 0 || config_.modules == 0) {
    return false;
  }
  pinMode(config_.dataPin, OUTPUT);
  pinMode(config_.clockPin, OUTPUT);
  pinMode(config_.csPin, OUTPUT);
  digitalWrite(config_.clockPin, LOW);
  digitalWrite(config_.csPin, HIGH);
  sendAll(kRegDisplayTest, 0);
  sendAll(kRegDecodeMode, 0);  // the bits are dots, not digits
  sendAll(kRegScanLimit, 7);   // all eight rows
  setPanelBrightness(config_.brightness);
  return true;
}

void Max7219Matrix::sendAll(uint8_t reg, uint8_t value) {
  uint8_t values[kMaxModules];
  memset(values, value, sizeof(values));
  send(reg, values);
}

void Max7219Matrix::send(uint8_t reg, const uint8_t* values) {
  // The first 16 bits shifted in end up in the module furthest from DIN, so
  // the last module goes first; CS rising makes every module take its own.
  digitalWrite(config_.csPin, LOW);
  for (int8_t module = static_cast<int8_t>(config_.modules - 1); module >= 0; --module) {
    shiftOut(config_.dataPin, config_.clockPin, MSBFIRST, reg);
    shiftOut(config_.dataPin, config_.clockPin, MSBFIRST, values[module]);
  }
  digitalWrite(config_.csPin, HIGH);
}

bool Max7219Matrix::drawPanel(const uint8_t* frame, uint8_t level) {
  if (level != level_) {
    level_ = level;
    sendIntensity(level);
  }
  const uint16_t across = static_cast<uint16_t>(8 * config_.modules);
  memset(digits_, 0, sizeof(digits_));
  for (uint16_t y = 0; y < height(); ++y) {
    for (uint16_t x = 0; x < width(); ++x) {
      if (!detail::PaintedPicture::lit(frame, width(), x, y)) {
        continue;
      }
      const detail::Point at = detail::rotate(x, y, config_.rotation, across, 8);
      const detail::Max7219Dot dot = detail::max7219Dot(wiring_, config_.modules, config_.inputRight, at.x, at.y);
      digits_[dot.module][dot.digit] |= static_cast<uint8_t>(1u << dot.bit);
    }
  }
  uint8_t values[kMaxModules];
  for (uint8_t digit = 0; digit < 8; ++digit) {
    for (uint8_t module = 0; module < config_.modules; ++module) {
      values[module] = digits_[module][digit];
    }
    send(static_cast<uint8_t>(kRegDigit0 + digit), values);
  }
  return true;
}

void Max7219Matrix::setPanelBrightness(uint8_t brightness) {
  brightness_ = brightness;
  sendIntensity(level_);
}

void Max7219Matrix::sendIntensity(uint8_t level) {
  // 16 steps; the power's dimming takes them down with the rest, but never
  // to dark - step 0 still glows.
  const int16_t intensity =
      brightness_ == 0 ? 0x100 : static_cast<int16_t>(((brightness_ >> 4) * static_cast<uint16_t>(level)) / 255);
  if (intensity == intensity_) {
    return;
  }
  intensity_ = intensity;
  if (intensity == 0x100) {
    sendAll(kRegShutdown, 0);
    return;
  }
  sendAll(kRegIntensity, static_cast<uint8_t>(intensity));
  sendAll(kRegShutdown, 1);
}

uint32_t Max7219Matrix::milliampsFor(const uint8_t* frame) const {
  if (frame == nullptr || brightness_ == 0) {
    return 0;
  }
  uint32_t lit = 0;
  for (uint16_t y = 0; y < height(); ++y) {
    for (uint16_t x = 0; x < width(); ++x) {
      lit += detail::PaintedPicture::lit(frame, width(), x, y) ? 1 : 0;
    }
  }
  return detail::max7219Milliamps(lit, static_cast<uint8_t>(brightness_ >> 4));
}

// --- WS2812 matrix ---------------------------------------------------------------------

Ws2812Matrix::Ws2812Matrix(const Ws2812MatrixConfig& config)
    : LedMatrix(ws2812Description(config)),
      config_(config),
      wiring_{config.width, config.height, config.columns, config.serpentine, config.startRight, config.startBottom} {}

bool Ws2812Matrix::beginPanel() {
  const uint32_t leds = static_cast<uint32_t>(config_.width) * config_.height;
  colours_ = static_cast<uint8_t*>(heap_caps_malloc(leds * 3, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  if (colours_ == nullptr) {
    return false;
  }
  memset(colours_, 0, leds * 3);
  return chain_.begin(config_.pin, leds, 3);
}

bool Ws2812Matrix::drawPanel(const uint8_t* frame, uint8_t level) {
  if (chain_.busy()) {
    return false;
  }
  for (uint16_t y = 0; y < config_.height; ++y) {
    for (uint16_t x = 0; x < config_.width; ++x) {
      const uint16_t pixel = detail::PaintedPicture::colour(frame, config_.width, x, y);
      uint8_t* led = colours_ + detail::ledIndex(wiring_, x, y) * 3;
      led[0] = expand5(pixel >> 11);
      led[1] = expand6((pixel >> 5) & 0x3F);
      led[2] = expand5(pixel & 0x1F);
    }
  }
  return chain_.write(colours_, config_.order, level);
}

uint32_t Ws2812Matrix::milliampsFor(const uint8_t* frame) const {
  uint32_t sum = 0;
  const uint32_t pixels = static_cast<uint32_t>(config_.width) * config_.height;
  for (uint32_t i = 0; i < pixels; ++i) {
    const uint16_t pixel = static_cast<uint16_t>(frame[i * 2] | (frame[i * 2 + 1] << 8));
    sum += expand5(pixel >> 11) + expand6((pixel >> 5) & 0x3F) + expand5(pixel & 0x1F);
  }
  return (sum * detail::kMilliampsPerChannel + 127) / 255;
}

}  // namespace anydeck
