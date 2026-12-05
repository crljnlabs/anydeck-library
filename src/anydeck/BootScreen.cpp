#include "BootScreen.h"

#include "Host.h"

#include <math.h>

namespace anydeck {
namespace detail {

namespace {

using boot_art::Image;

// --- the web intro's timeline, in ms from the start ---------------------------
constexpr uint32_t kLead = 340;     // the logo is there, resting
constexpr uint32_t kFace = 1320;    // the key has turned to face you
constexpr uint32_t kWait = 2130;    // ... and is left alone until here
constexpr uint32_t kName = 2930;    // the name has come out from behind it
constexpr uint32_t kAppear = 240;   // the logo's fade in, inside the lead
constexpr uint32_t kWheelFade = 300;

// Of the turn, the share spent settling the cap before the sweep begins; and
// where the icon's two acts hand over (AnydeckIcon.jsx's SEAT).
constexpr float kSettling = 0.24f;
constexpr float kSeat = 0.34f;

// About 30 frames a second: a frame is put together and pushed in well under
// half of that.
constexpr uint32_t kFrameMs = 33;

// The logo sits this much above the middle, to leave room for the wheel.
constexpr int16_t kLift = 14;
constexpr int16_t kWheelThickness = 3;
constexpr int16_t kWheelGap = 14;
constexpr uint16_t kWheelTrack = 0x2945;   // a dim grey on the ground
constexpr uint16_t kWheelArc = 0xF321;     // anydeck's orange, #f2650e
constexpr uint32_t kWheelTurnMs = 900;     // one turn
constexpr uint16_t kWordsColour = 0xAD55;  // a light grey, quieter than white

float easeOut(float t) { return 1 - (1 - t) * (1 - t) * (1 - t); }
float easeInOutQuad(float t) { return t < 0.5f ? 2 * t * t : 1 - (-2 * t + 2) * (-2 * t + 2) / 2; }
float between(uint32_t now, uint32_t from, uint32_t to) {
  if (now <= from) return 0;
  if (now >= to) return 1;
  return static_cast<float>(now - from) / static_cast<float>(to - from);
}

// Settling the cap is eased; the turn is a flipbook and wants even spacing
// (Intro.jsx's pose()).
float pose(float turn) {
  return turn < kSettling ? kSeat * easeOut(turn / kSettling)
                          : kSeat + (1 - kSeat) * ((turn - kSettling) / (1 - kSettling));
}

// `source` over `below` with an alpha of 0..255, per RGB565 component.
uint16_t blend(uint16_t source, uint16_t below, uint32_t alpha) {
  const uint32_t a = alpha, b = 255 - alpha;
  const uint32_t r = (((source >> 11) & 0x1F) * a + ((below >> 11) & 0x1F) * b + 127) / 255;
  const uint32_t g = (((source >> 5) & 0x3F) * a + ((below >> 5) & 0x3F) * b + 127) / 255;
  const uint32_t bl = ((source & 0x1F) * a + (below & 0x1F) * b + 127) / 255;
  return static_cast<uint16_t>((r << 11) | (g << 5) | bl);
}

void* bigAlloc(size_t bytes) {
  void* memory = ps_malloc(bytes);
  return memory != nullptr ? memory : malloc(bytes);
}

const Image& front() { return boot_art::kSweep[boot_art::kSweepCount - 1]; }

}  // namespace

void BootScreen::place(Display& display) {
  display_ = &display;
  const int16_t size = static_cast<int16_t>(boot_art::kKeySize);

  // Once the name is out, what can be seen of key and word is centred: the
  // key steps aside by that much, pushed by the word arriving.
  const int16_t visibleLeft = front().x;
  const int16_t visibleRight = boot_art::kWord.x + boot_art::kWord.width;
  asideFinal_ = size / 2 - (visibleLeft + visibleRight) / 2;

  // The area every frame covers, within the key's box: each picture where
  // the key starts, and where it ends up beside the word.
  int16_t left = INT16_MAX, top = INT16_MAX, right = INT16_MIN, bottom = INT16_MIN;
  auto cover = [&](const Image& image, int16_t dx) {
    left = min<int16_t>(left, dx + image.x);
    top = min<int16_t>(top, image.y);
    right = max<int16_t>(right, dx + image.x + image.width);
    bottom = max<int16_t>(bottom, image.y + image.height);
  };
  for (uint8_t i = 0; i < boot_art::kSeatCount; ++i) cover(boot_art::kSeat[i], 0);
  for (uint8_t i = 0; i < boot_art::kSweepCount; ++i) cover(boot_art::kSweep[i], 0);
  cover(front(), asideFinal_);
  cover(boot_art::kWord, asideFinal_);

  // A little above the middle, to leave room for the wheel; higher still
  // when the waiting screen's words would not fit below it.
  keyX_ = display.width() / 2 - size / 2;
  keyY_ = display.height() / 2 - size / 2 - kLift;
  const int16_t wordsBottom =
      keyY_ + bottom + kWheelGap + 2 * kWheelRadius + kWordsGap + 2 * kWordsLine;
  if (wordsBottom > display.safeBottom()) {
    keyY_ = max<int16_t>(keyY_ - (wordsBottom - display.safeBottom()), -top);
  }

  left_ = max<int16_t>(0, keyX_ + left);
  top_ = max<int16_t>(0, keyY_ + top);
  width_ = min<int16_t>(display.width(), keyX_ + right) - left_;
  height_ = min<int16_t>(display.height(), keyY_ + bottom) - top_;

  wheelX_ = display.width() / 2;
  wheelY_ = top_ + height_ + kWheelGap + kWheelRadius;
}

bool BootScreen::allocate() {
  if (width_ <= 0 || height_ <= 0) {
    return false;
  }
  buffer_ = static_cast<uint16_t*>(bigAlloc(static_cast<size_t>(width_) * height_ * sizeof(uint16_t)));
  return buffer_ != nullptr;
}

void BootScreen::push() {
  display_->gfx().pushImage(left_, top_, width_, height_, reinterpret_cast<const lgfx::rgb565_t*>(buffer_));
}

bool BootScreen::begin(Display& display) {
  place(display);
  if (!allocate()) {
    end();
    return false;
  }
  display.gfx().fillScreen(boot_art::kGround);
  started_ = false;
  shownKey_ = nullptr;
  return true;
}

void BootScreen::beginEnd(Display& display) {
  place(display);
  lgfx::LGFX_Device& gfx = display.gfx();
  // Around the logo only: coming from the boot screen, the logo stays put
  // instead of blinking.
  gfx.fillRect(0, 0, display.width(), top_, boot_art::kGround);
  gfx.fillRect(0, top_ + height_, display.width(), display.height() - top_ - height_, boot_art::kGround);
  gfx.fillRect(0, top_, left_, height_, boot_art::kGround);
  gfx.fillRect(left_ + width_, top_, display.width() - left_ - width_, height_, boot_art::kGround);
  if (allocate()) {
    compose(front(), wordColumns(1), 255, asideFinal_);
    push();
    end();
  } else {
    gfx.fillRect(left_, top_, width_, height_, boot_art::kGround);
  }
  // The wheel as it is once faded in.
  const uint32_t now = millis();
  started_ = true;
  startMs_ = now - kSettleMs - kWheelFade;
  lastFrameMs_ = now;
  drawWheel(now - startMs_);
}

void BootScreen::turnWheel() {
  if (!started_ || display_ == nullptr) {
    return;
  }
  const uint32_t now = millis();
  if (now - lastFrameMs_ < kFrameMs) {
    return;
  }
  lastFrameMs_ = now;
  drawWheel(now - startMs_);
}

void BootScreen::end() {
  free(buffer_);
  buffer_ = nullptr;
}

void BootScreen::update() {
  if (buffer_ == nullptr) {
    return;
  }
  const uint32_t now = millis();
  if (!started_) {
    started_ = true;
    startMs_ = now;
    lastFrameMs_ = now - kFrameMs;
  }
  if (now - lastFrameMs_ < kFrameMs) {
    return;
  }
  lastFrameMs_ = now;
  const uint32_t at = now - startMs_;

  // Which picture of the key: the cap settling, or a drawing of the turn.
  const float p = pose(between(at, kLead, kFace));
  const float turn = p > kSeat ? (p - kSeat) / (1 - kSeat) : 0;
  const Image* key;
  if (turn > 0) {
    key = &boot_art::kSweep[lroundf(turn * (boot_art::kSweepCount - 1))];
  } else {
    const float seat = easeInOutQuad(min(1.0f, p / kSeat));
    key = &boot_art::kSeat[lroundf(seat * (boot_art::kSeatCount - 1))];
  }

  const float reveal = easeOut(between(at, kWait, kName));
  const int16_t aside = static_cast<int16_t>(lroundf(asideFinal_ * reveal));
  const int16_t wordColumns = BootScreen::wordColumns(reveal);
  const uint8_t opacity = static_cast<uint8_t>(lroundf(255 * easeOut(between(at, 0, kAppear))));

  if (key != shownKey_ || wordColumns != shownWord_ || aside != shownAside_ || opacity != shownOpacity_) {
    compose(*key, wordColumns, opacity, aside);
    push();
    shownKey_ = key;
    shownWord_ = wordColumns;
    shownAside_ = aside;
    shownOpacity_ = opacity;
  }

  if (at >= kSettleMs) {
    drawWheel(at);
  }
}

int16_t BootScreen::wordColumns(float reveal) {
  // Columns of the word's picture uncovered: the clip is on the word's box,
  // which starts kWordX into the key's box; its picture starts at kWord.x.
  return reveal > 0 ? static_cast<int16_t>(lroundf(reveal * boot_art::kWordWidth)) - (boot_art::kWord.x - boot_art::kWordX)
                    : 0;
}

void BootScreen::compose(const Image& key, int16_t wordColumns, uint8_t opacity, int16_t aside) {
  for (int32_t i = 0, n = static_cast<int32_t>(width_) * height_; i < n; ++i) {
    buffer_[i] = boot_art::kGround;
  }
  // The word first: it comes out from behind the key.
  auto draw = [&](const Image& image, int16_t columns) {
    const int16_t originX = keyX_ + aside + image.x - left_;
    const int16_t originY = keyY_ + image.y - top_;
    uint32_t pixel = 0;
    const uint32_t pixels = static_cast<uint32_t>(image.width) * image.height;
    auto put = [&](uint8_t index) {
      const int16_t x = static_cast<int16_t>(pixel % image.width);
      const int16_t y = static_cast<int16_t>(pixel / image.width);
      ++pixel;
      if (index == 0 || x >= columns) {
        return;
      }
      const int16_t bx = originX + x;
      const int16_t by = originY + y;
      if (bx < 0 || by < 0 || bx >= width_ || by >= height_) {
        return;
      }
      const uint32_t alpha = static_cast<uint32_t>(image.alphas[index]) * opacity / 255;
      uint16_t& below = buffer_[by * width_ + bx];
      below = alpha >= 255 ? image.colours[index] : blend(image.colours[index], below, alpha);
    };
    for (uint32_t at = 0; at < image.length && pixel < pixels;) {
      const uint8_t header = image.data[at++];
      if (header < 128) {
        for (uint16_t k = 0; k <= header && at < image.length; ++k) {
          put(image.data[at++]);
        }
      } else {
        const uint8_t index = image.data[at++];
        for (uint16_t k = 0; k < header - 126; ++k) {
          put(index);
        }
      }
    }
  };
  if (wordColumns > 0) {
    draw(boot_art::kWord, wordColumns);
  }
  draw(key, INT16_MAX);
}

void BootScreen::drawWheel(uint32_t at) {
  // Fades in under the name, then turns: a quarter of orange on a dim ring,
  // its edges smoothed, put together in a buffer and pushed in one go.
  const uint32_t since = at - kSettleMs;
  const uint32_t fade = since >= kWheelFade ? 255 : since * 255 / kWheelFade;
  const uint16_t track = blend(kWheelTrack, boot_art::kGround, fade);
  const uint16_t arc = blend(kWheelArc, boot_art::kGround, fade);
  // Degrees, 0 pointing right and growing clockwise.
  const float start = static_cast<float>(since % kWheelTurnMs) * 360 / kWheelTurnMs;

  constexpr float kOuter = kWheelRadius;
  constexpr float kInner = kWheelRadius - kWheelThickness;
  constexpr float kCentre = kWheelBox / 2.0f;
  constexpr float kRadians = 3.14159265f / 180;
  for (int16_t y = 0; y < kWheelBox; ++y) {
    for (int16_t x = 0; x < kWheelBox; ++x) {
      const float dx = x + 0.5f - kCentre;
      const float dy = y + 0.5f - kCentre;
      const float d = sqrtf(dx * dx + dy * dy);
      // How much of the pixel the ring covers, across its width.
      const float ring = min(constrain(kOuter - d + 0.5f, 0.0f, 1.0f), constrain(d - kInner + 0.5f, 0.0f, 1.0f));
      uint16_t& pixel = wheel_[y * kWheelBox + x];
      if (ring <= 0) {
        pixel = boot_art::kGround;
        continue;
      }
      // How far inside the arc, in pixels along the ring: negative outside.
      float angle = atan2f(dy, dx) / kRadians - start;
      angle -= 360 * floorf(angle / 360);
      const float inside = angle < 90 ? min(angle, 90 - angle) : -min(angle - 90, 360 - angle);
      const float onArc = constrain(0.5f + inside * kRadians * d, 0.0f, 1.0f);
      const uint16_t colour = blend(arc, track, static_cast<uint32_t>(onArc * 255 + 0.5f));
      pixel = blend(colour, boot_art::kGround, static_cast<uint32_t>(ring * 255 + 0.5f));
    }
  }
  display_->gfx().pushImage(wheelX_ - kWheelBox / 2, wheelY_ - kWheelBox / 2, kWheelBox, kWheelBox,
                            reinterpret_cast<const lgfx::rgb565_t*>(wheel_));
}

// --- the waiting screen ----------------------------------------------------------

void WaitingScreen::begin(Display& display) {
  display_ = &display;
  picture_.beginEnd(display);
  drawWords();
}

void WaitingScreen::update() {
  picture_.turnWheel();
  // anydeck opened the device, or the computer let go of it, while this was
  // shown.
  if (display_ != nullptr && anydeckOpened() != shownOpened_) {
    drawWords();
  }
}

void WaitingScreen::drawWords() {
  Display& display = *display_;
  shownOpened_ = anydeckOpened();
  // Font 2 has no umlauts: the words are picked to need none. Font 0 when a
  // narrow display has no room for it.
  static const char* const kNoConnection[] = {"Es konnte keine Verbindung", "aufgebaut werden"};
  static const char* const kConnected[] = {"Anydeck verbunden", ""};
  const char* const* lines = shownOpened_ ? kConnected : kNoConnection;
  lgfx::LGFX_Device& gfx = display.gfx();
  const lgfx::IFont* font = &lgfx::fonts::Font2;
  if (gfx.textWidth(kNoConnection[0], font) > display.safeWidth()) {
    font = &lgfx::fonts::Font0;  // the same font for both, chosen by the longer words
  }
  // The other words, whichever were there, go first: the new ones may be
  // shorter, or fewer.
  const int16_t width = display.safeWidth();
  gfx.fillRect(picture_.wordsX() - width / 2, picture_.wordsY(), width, 2 * BootScreen::kWordsLine,
               boot_art::kGround);
  gfx.setTextDatum(lgfx::textdatum::top_center);
  gfx.setTextColor(kWordsColour, boot_art::kGround);
  for (uint8_t i = 0; i < 2; ++i) {
    if (lines[i][0] != '\0') {
      gfx.drawString(lines[i], picture_.wordsX(), picture_.wordsY() + i * BootScreen::kWordsLine, font);
    }
  }
}

}  // namespace detail
}  // namespace anydeck
