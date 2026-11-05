// What the PC sends to one display, whichever way it sends it: in pieces the
// device lays over each other (DisplayFeed, colour displays), or painted,
// finished pictures in the display's own pixel format (PaintedFeed, one-bit
// OLEDs).

#pragma once

#include <Arduino.h>

namespace anydeck {

class Display;

namespace detail {

class Feed {
 public:
  virtual ~Feed() = default;

  // Allocates the pictures. False if there is no memory for them; the feed
  // then ignores everything and the device's own screen stays.
  virtual bool begin(Display& display) = 0;

  // From the USB task: one report 0x20 without its id, naming this display -
  // or "show", or "own screen" for every display.
  virtual void receive(const uint8_t* packet, uint16_t length) = 0;

  // From the main loop: pushes what a "show" asked for. True while the PC's
  // picture is on the panel - the own screen must not draw then.
  virtual bool update() = 0;

  // From the main loop: the brightness the PC asked for since the last call,
  // or -1. The device applies it: asleep, it keeps it for the wake.
  virtual int16_t takeBrightness() = 0;

  // While held, pictures are taken but not pushed - the boot screen is on a
  // panel. Released, the whole of the last picture goes out at once.
  virtual void setHeld(bool held) = 0;
  // A "show" has come since the start, held or not.
  virtual bool hasPicture() const = 0;

  // From the main loop: the PC asked for the device's own screen back, once.
  virtual bool takeOwnScreenRequest() = 0;

  // For the serial report: pictures refused for want of memory, and dropped
  // because a packet was missing or the data ran out.
  virtual uint32_t refusedForMemory() const = 0;
  virtual uint32_t dropped() const = 0;
};

}  // namespace detail
}  // namespace anydeck
