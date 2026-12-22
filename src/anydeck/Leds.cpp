#include "Leds.h"

#include <esp32-hal-rmt.h>
#include <esp_heap_caps.h>

namespace anydeck {

namespace {

void* allocate(size_t bytes) {
  void* memory = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (memory != nullptr) {
    memset(memory, 0, bytes);
  }
  return memory;
}

// --- the WS2812's timing, in ticks of 100 ns -----------------------------------
// A bit is 1.2 µs: a 1 high for 0.8 µs, a 0 for 0.4 µs - within what WS2812,
// WS2812B and SK6812 all take (±150 ns). After the last bit the line stays low
// for 300 µs, which every one of them takes as "light what came".
constexpr uint32_t kTickHz = 10000000;
constexpr uint16_t kLong = 8;
constexpr uint16_t kShort = 4;
constexpr uint16_t kLatchTicks = 1500;  // twice: 300 µs

// Where each colour of red, green, blue comes in a chip's order.
constexpr uint8_t kOrders[][3] = {
    {0, 1, 2},  // RGB
    {0, 2, 1},  // RBG
    {1, 0, 2},  // GRB
    {1, 2, 0},  // GBR
    {2, 0, 1},  // BRG
    {2, 1, 0},  // BGR
};

}  // namespace

// --- LedGroup ----------------------------------------------------------------------

uint8_t LedGroup::bytesPerLed() const {
  switch (colour_) {
    case LedColour::kMono: return 1;
    case LedColour::kRgbw: return 4;
    default: return 3;
  }
}

detail::LedGroupEntry LedGroup::entry(uint8_t index) const {
  detail::LedGroupEntry entry;
  entry.count = layout_.count;
  entry.colour = static_cast<uint8_t>(colour_);
  entry.shape = static_cast<uint8_t>(layout_.shape);
  entry.index = index;
  entry.startAngle = layout_.startAngle;
  entry.direction = layout_.reversed ? 1 : 0;
  entry.sizeTenthMm = layout_.sizeTenthMm;
  // Told only when writing takes longer than a picture at 30 a second.
  const uint16_t writing = writeMs();
  entry.minFrameMs = layout_.minFrameMs > 0 ? layout_.minFrameMs
                                            : static_cast<uint8_t>(writing > 33 ? (writing > 255 ? 255 : writing) : 0);
  entry.light = layout_.lightColour;
  return entry;
}

bool LedGroup::begin() {
  const size_t bytes = static_cast<size_t>(layout_.count) * bytesPerLed();
  auto* memory = static_cast<uint8_t*>(allocate(bytes * 4));
  if (memory == nullptr || layout_.count == 0) {
    return false;
  }
  lit_ = memory + bytes * 2;
  dark_ = memory + bytes * 3;
  if (!beginChip()) {
    free(memory);
    lit_ = nullptr;
    dark_ = nullptr;
    return false;
  }
  portENTER_CRITICAL(&lock_);
  buffer_.begin(layout_.count, bytesPerLed(), memory, memory + bytes);
  ready_ = true;
  portEXIT_CRITICAL(&lock_);
  // Whatever the LEDs came up with: dark until the PC lights them.
  writeChip(dark_, 255);
  return true;
}

void LedGroup::receive(const uint8_t* packet, uint16_t length) {
  portENTER_CRITICAL(&lock_);
  buffer_.receive(packet, length);
  portEXIT_CRITICAL(&lock_);
}

void LedGroup::show() {
  portENTER_CRITICAL(&lock_);
  fresh_ = buffer_.show() || fresh_;
  portEXIT_CRITICAL(&lock_);
}

void LedGroup::dark() {
  portENTER_CRITICAL(&lock_);
  fresh_ = buffer_.dark() || fresh_;
  portEXIT_CRITICAL(&lock_);
}

bool LedGroup::take() {
  if (!ready_) {
    return false;
  }
  portENTER_CRITICAL(&lock_);
  const bool fresh = fresh_;
  if (fresh) {
    memcpy(lit_, buffer_.shown(), buffer_.bytes());
    fresh_ = false;
  }
  portEXIT_CRITICAL(&lock_);
  if (fresh) {
    milliamps_ = countsTowardPower() ? detail::LedBuffer::milliamps(lit_, buffer_.bytes()) : 0;
  }
  return fresh;
}

bool LedGroup::light(uint8_t level) { return !ready_ || writeChip(lit_, level); }

bool LedGroup::lightDark() { return !ready_ || writeChip(dark_, 255); }

// --- the WS2812 chain ------------------------------------------------------------

namespace detail {

bool Ws2812Chain::begin(int8_t pin, uint32_t leds, uint8_t bytesPerLed) {
  if (pin < 0 || leds == 0) {
    return false;
  }
  pin_ = pin;
  leds_ = leds;
  bytesPerLed_ = bytesPerLed;
  const size_t symbols = leds * bytesPerLed * 8 + 1;
  symbols_ = allocate(symbols * sizeof(rmt_data_t));
  rests_ = static_cast<uint8_t*>(allocate(leds * bytesPerLed));
  if (symbols_ == nullptr || rests_ == nullptr) {
    free(symbols_);
    free(rests_);
    symbols_ = nullptr;
    rests_ = nullptr;
    return false;
  }
  memset(rests_, 0, leds * bytesPerLed);
  if (!rmtInit(pin_, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, kTickHz)) {
    free(symbols_);
    symbols_ = nullptr;
    return false;
  }
  begun_ = true;
  return true;
}

bool Ws2812Chain::busy() const { return begun_ && !rmtTransmitCompleted(pin_); }

bool Ws2812Chain::write(const uint8_t* colours, ColourOrder order, uint8_t level) {
  if (!begun_) {
    return true;  // nothing to write to
  }
  if (busy()) {
    return false;
  }
  // Dimmed, a value mostly falls between two steps - and dim, those steps
  // are coarse: a purple at a tenth of a strip's power is red 1, green 0,
  // blue 3, and shows blue (Jonathan, 13.11.). So each write takes the step
  // below or above, carrying what is left over to the next one: written
  // again and again, as fast as the chain goes, each colour is on average
  // what it should be. Under a quarter step it stays off - so rare a blink
  // would flicker.
  const bool dither = level < 255;
  if (!dither && dithering_) {
    memset(rests_, 0, leds_ * bytesPerLed_);
  }
  bool between = false;
  uint8_t* rest = rests_;
  auto* symbol = static_cast<rmt_data_t*>(symbols_);
  const uint8_t* places = kOrders[static_cast<uint8_t>(order) % 6];
  for (uint32_t led = 0; led < leds_; ++led) {
    const uint8_t* colour = colours + led * bytesPerLed_;
    for (uint8_t n = 0; n < bytesPerLed_; ++n) {
      // A chip of one colour takes its byte as it is; white comes last.
      const uint8_t from = bytesPerLed_ >= 3 && n < 3 ? places[n] : n;
      uint8_t value = colour[from];
      if (dither) {
        const uint16_t exact = static_cast<uint16_t>(value) * level;  // in 1/255 steps
        if (exact < 255 / 4) {
          value = 0;
          *rest = 0;
        } else {
          const uint16_t carried = exact + *rest;
          value = static_cast<uint8_t>(carried / 255);
          *rest = static_cast<uint8_t>(carried % 255);
          between = between || *rest != 0;
        }
      }
      ++rest;
      for (uint8_t bit = 0x80; bit != 0; bit >>= 1) {
        const bool one = (value & bit) != 0;
        symbol->level0 = 1;
        symbol->duration0 = one ? kLong : kShort;
        symbol->level1 = 0;
        symbol->duration1 = one ? kShort : kLong;
        ++symbol;
      }
    }
  }
  symbol->level0 = 0;
  symbol->duration0 = kLatchTicks;
  symbol->level1 = 0;
  symbol->duration1 = kLatchTicks;
  ++symbol;
  dithering_ = between;
  return rmtWriteAsync(pin_, static_cast<rmt_data_t*>(symbols_), symbol - static_cast<rmt_data_t*>(symbols_));
}

uint16_t Ws2812Chain::writeMs(uint32_t leds, uint8_t bytesPerLed) {
  // 1.2 µs a bit, plus the 300 µs at the end.
  return static_cast<uint16_t>((leds * bytesPerLed * 8 * 12 / 10 + 300 + 999) / 1000);
}

}  // namespace detail

// --- Ws2812 ------------------------------------------------------------------------

Ws2812::Ws2812(const Ws2812Config& config)
    : LedGroup(config.white ? LedColour::kRgbw : LedColour::kRgb,
               LedLayout{
                   .count = config.count,
                   .shape = config.shape,
                   .startAngle = config.startAngle,
                   .reversed = config.reversed,
                   .sizeTenthMm = config.sizeTenthMm,
                   .minFrameMs = config.minFrameMs,
               }),
      config_(config) {}

bool Ws2812::beginChip() { return chain_.begin(config_.pin, config_.count, bytesPerLed()); }

bool Ws2812::writeChip(const uint8_t* colours, uint8_t level) { return chain_.write(colours, config_.order, level); }

}  // namespace anydeck
