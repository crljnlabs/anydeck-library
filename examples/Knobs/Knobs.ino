// Two keys and two rotary encoders, no display: a small knob box. One
// encoder has a push button, the other has none.
//
// Shows the callbacks too: the board's LED lights while the first key is
// held. anydeck is told either way.

#include <Anydeck.h>

anydeck::Key mute(7);
anydeck::Key record(6);
anydeck::RotaryEncoder volume(12, 13, 11);                       // A, B, push button
anydeck::RotaryEncoder scrub(9, 10, anydeck::RotaryEncoder::kNoButton);

Anydeck device({.manufacturer = "me", .product = "knob-box"}, mute, record, volume, scrub);

void setup() {
#ifdef LED_BUILTIN
  pinMode(LED_BUILTIN, OUTPUT);
  mute.onChange([](bool pressed) { digitalWrite(LED_BUILTIN, pressed ? HIGH : LOW); });
#endif
  device.begin();
}

void loop() { device.loop(); }
