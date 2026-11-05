// What the PC sends to the display: report 0x20.
//
// The PC draws, the device puts together. The PC sends pieces - pictures with
// transparency, already drawn - and where each goes; the device keeps them and
// lays them over each other itself. It knows no fonts, no elements, nothing of
// what a piece shows: a moved piece is a new place, a faded one a new opacity,
// a bar's value the share of its fill to show - a few bytes, not its pixels.
//
// Every packet is one report 0x20 of 63 bytes, its first byte says what it is:
//
//   0x02 data        number within the piece (2), then up to 60 bytes
//   0x03 show        what changed since the last show appears at once
//   0x04 brightness  display (1), 0..255
//   0x05 own screen  display (1): it goes back to the device's own screen;
//                    0xFF: every display does, and the LEDs
//   0x06 clear       display (1): every piece gone
//   0x07 piece       display, id (1 each), x, y (2 each, signed), width, height
//                    (2 each), form (1), length of the colours, length of the
//                    alpha (4 each), with form bit 2 a key (8); the data
//                    follows in 0x02 packets, colours then alpha
//   0x08 place       display, id, x, y, opacity (0..255), reveal (1), amount
//                    (2, 0..65535), start, sweep (2 each, degrees, signed),
//                    centre x, centre y (2 each, from the piece's corner)
//   0x09 remove      display, id
//   0x0A keep        display (1), key (8), width, height (2 each), form (1),
//                    length of the colours, length of the alpha (4 each); the
//                    data follows - a picture kept, not shown
//   0x0B use         display, id (1 each), key (8), x, y (2 each, signed):
//                    the piece shows the kept picture
//   0x0C forget      display (1), key (8)
//
// Form: bit 0 an alpha follows, bit 1 the colours are QOI565 (Qoi565.h)
// rather than PackBits, bit 2 the picture is also kept under the key.
//
// Kept pictures: the PC keeps pictures here under keys of its choosing and
// shows one again with "use" - a page or a profile seen before comes back
// without its pixels. The PC keeps count of the room (the capability report
// says how much); keeping a key again replaces it, "forget" and "clear" let
// go. A piece showing a kept picture that is forgotten keeps showing it.
//
// All numbers little endian. Colours are RGB565, PackBits on whole pixels: a
// header byte n of 0..127 is followed by n + 1 literal pixels, 128..255 by one
// pixel that repeats n - 126 times. The alpha is PackBits the same way on
// bytes. Pieces are drawn in the order of their ids, 0 at the bottom - the PC
// sends the background as piece 0. A piece sent again under its id keeps its
// opacity and share, and takes the new x and y.
//
// Reveal - which share of a piece shows (amount / 65535 of it):
//   0 all of it    1 from the left    2 from the bottom    3 from the right
//   4 from the top     5 clockwise from `start` over `sweep` degrees, around
//                      the centre (0° points right, angles grow clockwise)
//
// Each display has a feed of its own; the device hands it the packets that
// name it, and the data after them. Packets arrive on the USB task. Pieces are only decoded into PSRAM there -
// drawing over SPI would hold up USB - and the main loop puts together what
// changed and pushes it to the panel when a "show" came in.

#pragma once

#include <Arduino.h>

#include <atomic>

#include "Qoi565.h"

namespace anydeck {

class Display;

namespace detail {

class DisplayFeed {
 public:

  // Allocates the frame buffer. False if there is no memory for it; the feed
  // then ignores everything and the device's own screen stays.
  bool begin(Display& display);

  // From the USB task: one report 0x20 without its id.
  void receive(const uint8_t* packet, uint16_t length);

  // From the main loop: puts together and pushes what a "show" asked for and
  // frees what was replaced. True while the PC's picture is on the panel - the
  // own screen must not draw then.
  bool update();

  // From the main loop: the brightness the PC asked for since the last call,
  // or -1. The device applies it: asleep, it keeps it for the wake.
  int16_t takeBrightness();

  // While held, pictures are put together but not pushed - the boot screen is
  // on the panel. Released, the whole of the last picture goes out at once.
  void setHeld(bool held) { held_ = held; }
  // A "show" has come since the start, held or not.
  bool hasPicture() const { return everShown_; }

  // From the main loop: the PC asked for the device's own screen back, once.
  bool takeOwnScreenRequest();

  static constexpr uint8_t kMaxPieces = 64;
  // Pictures kept at most - the PC keeps none under 4 KB, so the room the
  // capability report gives (1 MB) holds no more than this.
  static constexpr uint16_t kMaxKept = 256;

  // For the serial report: pieces refused for want of memory, and dropped
  // because a packet was missing or the data ran out.
  uint32_t refusedForMemory() const { return refusedForMemory_; }
  uint32_t dropped() const { return dropped_; }

 private:
  struct Piece {
    bool used = false;
    int16_t x = 0, y = 0;
    uint16_t w = 0, h = 0;
    uint16_t* colours = nullptr;
    uint8_t* alpha = nullptr;  // nullptr: every pixel covers
    uint8_t opacity = 255;
    uint8_t reveal = 0;
    uint16_t amount = 65535;
    int16_t start = 0, sweep = 360;
    int16_t centreX = 0, centreY = 0;
    int16_t kept = -1;  // a kept picture it shows, not its own memory; -1 none
  };

  struct Kept {
    bool used = false;
    bool forgotten = false;  // its key is gone; it waits for the pieces showing it
    uint8_t key[8] = {};
    uint16_t w = 0, h = 0;
    uint16_t* colours = nullptr;
    uint8_t* alpha = nullptr;
    uint16_t users = 0;  // pieces showing it
  };

  void beginPiece(const uint8_t* payload, uint16_t length);
  void beginKeep(const uint8_t* payload, uint16_t length);
  bool startIncoming(uint16_t w, uint16_t h, uint8_t form, uint32_t colourBytes, uint32_t alphaBytes);
  void use(const uint8_t* payload, uint16_t length);
  void forget(const uint8_t* payload, uint16_t length);
  // Under lock_: what a piece showed goes - its own memory, or its share of
  // a kept picture.
  void release(Piece& piece);
  // Under lock_: a picture kept under `key`, replacing one there; its index,
  // or -1 when the table is full.
  int16_t storeKept(const uint8_t* key, const Piece& picture);
  int16_t findKept(const uint8_t* key) const;
  void forgetKept(int16_t index);
  void data(const uint8_t* payload, uint16_t length);
  void decode(uint8_t byte);
  void put(uint16_t value);
  void finishPiece();
  void dropIncoming();
  void place(const uint8_t* payload, uint16_t length);
  void remove(uint8_t id);
  void clear();
  void show();

  // Under lock_: a piece's area is to be put together again.
  void markDirty(int16_t x, int16_t y, int16_t w, int16_t h);
  // Under lock_: memory the main loop frees once nothing draws with it.
  void discard(void* memory);

  void compose(const Piece* pieces, int16_t left, int16_t top, int16_t right, int16_t bottom);
  static bool revealed(const Piece& piece, int16_t x, int16_t y);

  Display* display_ = nullptr;
  int16_t width_ = 0;
  int16_t height_ = 0;
  uint16_t* frame_ = nullptr;

  // Written by the USB task under lock_, read by the loop as a copy.
  Piece pieces_[kMaxPieces];
  Kept kept_[kMaxKept];

  // --- the piece being received (USB task only) ----------------------------
  bool receiving_ = false;
  Piece incoming_;
  uint8_t incomingId_ = 0;
  bool keepOnly_ = false;      // 0x0A: kept, not shown
  bool keepIt_ = false;        // 0x07 with form bit 2: shown and kept
  uint8_t incomingKey_[8] = {};
  bool qoiColours_ = false;    // the colours come as QOI565
  Qoi565 qoi_;
  bool inAlpha_ = false;       // decoding the alpha plane, after the colours
  uint32_t bytesLeft_ = 0;     // of the current plane
  uint32_t alphaBytes_ = 0;    // of the alpha plane, to come
  uint32_t written_ = 0;       // values of the current plane
  uint16_t nextNumber_ = 0;

  // Decoder state, so a pixel or a PackBits run may span two packets.
  uint8_t lowByte_ = 0;
  bool haveLowByte_ = false;
  uint8_t literalsLeft_ = 0;
  uint8_t repeatCount_ = 0;
  bool needHeader_ = true;

  // --- what changed since the last show (USB task writes, loop reads) ------
  int16_t dirtyLeft_ = INT16_MAX, dirtyTop_ = INT16_MAX;
  int16_t dirtyRight_ = -1, dirtyBottom_ = -1;  // exclusive
  portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;

  // Handed to the main loop under lock_.
  bool showPending_ = false;
  int16_t showLeft_ = 0, showTop_ = 0, showRight_ = 0, showBottom_ = 0;
  int16_t brightnessPending_ = -1;
  bool ownScreenPending_ = false;

  static constexpr uint16_t kGarbage = 2 * (kMaxPieces + kMaxKept) + 8;
  void* garbage_[kGarbage] = {};
  uint16_t garbageCount_ = 0;

  void push(int16_t left, int16_t top, int16_t right, int16_t bottom);

  // --- loop only ------------------------------------------------------------
  bool active_ = false;  // the PC's picture is on the panel
  bool held_ = false;
  bool pushAll_ = false;
  bool everShown_ = false;
  int16_t brightness_ = -1;

  std::atomic<uint32_t> refusedForMemory_{0};
  std::atomic<uint32_t> dropped_{0};
};

}  // namespace detail
}  // namespace anydeck
