#include "StatusScreen.h"

namespace anydeck {

namespace {

// --- palette ---------------------------------------------------------------
constexpr uint16_t kColorBackground = 0x0861;  // near black, slightly blue
constexpr uint16_t kColorPanel = 0x18E3;       // tile and panel fill
constexpr uint16_t kColorAccent = 0x05FF;      // cyan
constexpr uint16_t kColorAccentWarm = 0xFD20;  // amber
constexpr uint16_t kColorMuted = 0x8410;

// --- layout ----------------------------------------------------------------
// All of it is derived from the display's safe area, because a panel's glass
// may have rounded corners: nothing readable may sit in the outer pixels. The
// numbers below are the heights of the horizontal bands and the gaps between
// them; the widths follow from the safe area at runtime.
constexpr int16_t kHeaderHeight = 30;
constexpr int16_t kBandGap = 8;
// Tall enough to contain font 7, which is 48 px, without clipping it.
constexpr int16_t kEncoderHeight = 66;
constexpr int16_t kTileGap = 8;
constexpr uint8_t kMaxTileColumns = 4;

// Zeroes the counter when the encoder button is released again within this long.
constexpr uint16_t kResetPressMs = 600;

uint8_t tileRows(uint8_t keys) { return static_cast<uint8_t>((keys + kMaxTileColumns - 1) / kMaxTileColumns); }

uint8_t tileColumns(uint8_t keys) {
  const uint8_t rows = tileRows(keys);
  return rows == 0 ? 0 : static_cast<uint8_t>((keys + rows - 1) / rows);
}

}  // namespace

void StatusScreen::begin(Display& display) {
  display_ = &display;
  drawChrome();
  if (encoders_ > 0) {
    drawEncoder();
  }
  drawKeyTiles(true);
}

void StatusScreen::drawChrome() {
  lgfx::LGFX_Device& gfx = display_->gfx();
  gfx.fillScreen(kColorBackground);

  const int16_t left = display_->safeLeft();
  const int16_t right = display_->safeRight();
  const int16_t top = display_->safeTop();

  gfx.setTextDatum(lgfx::textdatum::middle_left);
  gfx.setTextColor(kColorAccent, kColorBackground);
  gfx.drawString("ANYDECK", left, top + kHeaderHeight / 2, &lgfx::fonts::Font4);

  // What the device is made of: keys, then encoders.
  char parts[16];
  snprintf(parts, sizeof(parts), "KEYPAD %u+%u", keys_, encoders_);
  gfx.setTextDatum(lgfx::textdatum::middle_right);
  gfx.setTextColor(kColorMuted, kColorBackground);
  gfx.drawString(parts, right, top + kHeaderHeight / 2, &lgfx::fonts::Font2);

  // Hairline under the header, inset like everything else.
  gfx.drawFastHLine(left, top + kHeaderHeight, right - left, kColorPanel);
}

void StatusScreen::drawEncoder() {
  lgfx::LGFX_Device& gfx = display_->gfx();

  const int16_t left = display_->safeLeft();
  const int16_t width = display_->safeWidth();
  const int16_t top = display_->safeTop() + kHeaderHeight + kBandGap;
  const int16_t middle = top + kEncoderHeight / 2;

  const uint16_t frame = encoderHeld_ ? kColorAccent : kColorPanel;
  gfx.drawRoundRect(left, top, width, kEncoderHeight, 6, frame);

  // Clear the inside only, one pixel inside the border, so the frame survives.
  gfx.fillRect(left + 2, top + 2, width - 4, kEncoderHeight - 4, kColorBackground);

  gfx.setTextDatum(lgfx::textdatum::top_left);
  gfx.setTextColor(kColorMuted, kColorBackground);
  gfx.drawString("ENCODER", left + 12, top + 7, &lgfx::fonts::Font2);

  // Font 7 is the seven-segment face: digits and '-' only, which is all a
  // signed counter needs.
  char buffer[12];
  snprintf(buffer, sizeof(buffer), "%ld", static_cast<long>(encoderPosition_));
  gfx.setTextDatum(lgfx::textdatum::middle_right);
  gfx.setTextColor(kColorAccent, kColorBackground);
  gfx.drawString(buffer, left + width - 14, middle, &lgfx::fonts::Font7);

  // Direction marker: a triangle pointing the way the encoder last moved.
  const int16_t markerX = left + 26;
  const int16_t markerY = middle + 12;
  if (encoderDirection_ > 0) {
    gfx.fillTriangle(markerX - 8, markerY + 6, markerX + 8, markerY + 6, markerX, markerY - 8, kColorAccentWarm);
  } else if (encoderDirection_ < 0) {
    gfx.fillTriangle(markerX - 8, markerY - 8, markerX + 8, markerY - 8, markerX, markerY + 6, kColorAccentWarm);
  }

  drawnEncoderPosition_ = encoderPosition_;
  drawnEncoderDirection_ = encoderDirection_;
  drawnEncoderHeld_ = encoderHeld_;
}

int16_t StatusScreen::tilesTop() const {
  int16_t top = display_->safeTop() + kHeaderHeight + kBandGap;
  if (encoders_ > 0) {
    top += kEncoderHeight + kBandGap;
  }
  return top;
}

void StatusScreen::drawKeyTiles(bool all) {
  if (keys_ == 0) {
    return;
  }
  lgfx::LGFX_Device& gfx = display_->gfx();

  const uint8_t columns = tileColumns(keys_);
  const uint8_t rows = tileRows(keys_);
  const int16_t left = display_->safeLeft();
  const int16_t width = display_->safeWidth();
  const int16_t top = tilesTop();
  const int16_t height = display_->safeBottom() - top;

  const int16_t tileWidth = (width - (columns - 1) * kTileGap) / columns;
  const int16_t tileHeight = (height - (rows - 1) * kTileGap) / rows;

  for (uint8_t index = 0; index < keys_; ++index) {
    const bool pressed = (keyMask_ >> index) & 1;
    if (!all && pressed == static_cast<bool>((drawnKeyMask_ >> index) & 1)) {
      continue;
    }

    const uint8_t row = index / columns;
    const uint8_t column = index % columns;
    const int16_t x = left + column * (tileWidth + kTileGap);
    const int16_t y = top + row * (tileHeight + kTileGap);

    const uint16_t fill = pressed ? kColorAccent : kColorPanel;
    gfx.fillRoundRect(x, y, tileWidth, tileHeight, 6, fill);
    gfx.setTextDatum(lgfx::textdatum::middle_center);
    gfx.setTextColor(pressed ? kColorBackground : kColorMuted, fill);
    gfx.drawNumber(index + 1, x + tileWidth / 2, y + tileHeight / 2, &lgfx::fonts::Font4);
  }

  drawnKeyMask_ = keyMask_;
}

void StatusScreen::onEncoderTurn(uint8_t index, int8_t direction, int32_t position) {
  if (index != 0) {
    return;  // only the first encoder has a panel
  }
  encoderPosition_ = position;
  encoderDirection_ = direction;
}

void StatusScreen::onEncoderButton(uint8_t index, bool pressed) {
  if (index != 0) {
    return;
  }
  encoderHeld_ = pressed;
  if (pressed) {
    encoderPressedAtMs_ = millis();
    return;
  }
  // A short press zeroes the counter; holding it longer is just a highlight, so
  // the reset cannot happen by accident while the knob is being gripped.
  if (millis() - encoderPressedAtMs_ <= kResetPressMs) {
    encoderPosition_ = 0;
    encoderDirection_ = 0;
  }
}

void StatusScreen::onKey(uint8_t index, bool pressed) {
  if (index >= keys_) {
    return;
  }
  if (pressed) {
    keyMask_ |= 1u << index;
  } else {
    keyMask_ &= ~(1u << index);
  }
}

void StatusScreen::update() {
  if (display_ == nullptr) {
    return;
  }
  if (encoders_ > 0 && (encoderPosition_ != drawnEncoderPosition_ || encoderDirection_ != drawnEncoderDirection_ ||
                        encoderHeld_ != drawnEncoderHeld_)) {
    drawEncoder();
  }
  if (keyMask_ != drawnKeyMask_) {
    drawKeyTiles(false);
  }
}

}  // namespace anydeck
