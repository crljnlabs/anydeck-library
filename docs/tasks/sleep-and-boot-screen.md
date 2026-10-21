# Sleep and boot screen

**Status:** built and compiling (keypad 579 KB of 1.3 MB flash); not yet on
the device.
**Next step:** Jonathan flashes the keypad and checks the points under "Test
on the device".

Jonathan's round of 2026-10-21, after the library was extracted.

## The points

1. **Sleep, as frugal as possible while the Mac (USB) can still wake it.**
   Display sleep (a) is wanted; following the Mac into its sleep (b) too. The
   keypad waking the Mac is nice to have; the Mac waking the keypad matters.
   Deep sleep (c) is out: it switches USB off, the Mac sees an unplug, and
   nothing over USB can wake it.
2. **A boot screen in the library**, with a loading wheel, playing anydeck's
   web intro (frontend `components/Intro`, `components/AnydeckIcon`) centred
   and at its size instead of travelling into the corner. Fallbacks, if the
   whole thing is too much: the resting logo and the name coming out; or the
   resting logo alone.
3. **Two TFT displays?** A question only - answered in the chat.

## Concept

### 1. Sleep

Three states:

| State | When | What is off | Woken by |
|---|---|---|---|
| awake | | nothing | |
| display asleep | the device's own screen has been shown `sleepAfterMs` without input | backlight, panel (ST7789 sleep-in) | a key, the knob, the PC drawing |
| suspended | the Mac suspends the USB bus (it sleeps) | backlight, panel; CPU at 80 MHz; the loop waits 10 ms per pass | the Mac resuming the bus; a key or the knob wakes the Mac if it allowed remote wakeup |

- Brightness 0 from the PC also puts the panel to sleep, and any brightness
  above 0 wakes it. The PC decides there: a key does not light a display the
  PC turned off (anydeck plans "a key wakes it" on its side, where it sees
  the key anyway).
- The idle timer only runs while the device shows its own screen. While the
  PC draws, the PC decides - anydeck's "Display schlafen lassen" task.
- No change to the device contract: brightness 0 exists, the rest is the
  device's own business.
- 80 MHz, not lower: below that the CPU runs off the crystal and the PLL the
  USB peripheral needs can stop. Light sleep during suspend would save more,
  but has to be measured on the device first: it may stop the USB peripheral.
- `Identity::canWakeComputer` sets the remote-wakeup bit in the configuration
  descriptor; the keypad turns it on.

### 2. Boot screen

- The web intro's artwork is SVG: a resting pose whose cap settles onto the
  stem, then 13 drawings from different angles, shown in order. The word
  ("nydeck", after the A on the keycap) is revealed by a clip while the key
  steps aside to keep the pair centred.
- Rendered on the Mac by headless Chrome from the frontend's own source
  (a tool in `tools/boot-art`), at the device's size, with alpha; quantised to
  a palette per image and run-length coded; stored in flash as a generated
  source file.
- On the device: composed frame by frame into a sprite of the logo's area and
  pushed, from the main loop - inputs and USB keep running.
- Timeline as on the web, without the travel: fade in, hold, the cap seats and
  the key turns to face you, hold, the name comes out, hold; then a loading
  wheel below while the device waits for the PC's first picture.
- Ends when the PC's first picture is there (shown at once, whole), or after
  8 s without one, or when no PC is connected: then the own screen.
- The word is set in Ubuntu Bold, the face anydeck's app ships since
  `feat/ubuntu-font` (first Inter, while the web still used the system font:
  Apple's SF Pro may not be shipped as pictures). The A on the keycap is
  Arial Black, as the web shows it on a Mac.

## Progress

- [x] 1. sleep: three states in Device, panel sleep in Display, brightness
      from the PC applied by the device
- [x] 2. boot art tool: 22 pictures, 98 KB; preview frames checked by eye -
      centred by what can be seen, not by the pictures' boxes (the web centres
      the boxes, which put the pair 10 px right of the middle here)
- [x] 2. boot screen on the device; the feed holds the PC's pictures until it
      ends
- [x] README, keypad's main.cpp (5 min, canWakeComputer), builds

## Test on the device

1. Boot: logo fades in, cap seats, key turns, "nydeck" comes out, wheel turns.
   With anydeck running the PC's picture follows within seconds; without it,
   the status screen after 8 s.
2. Turning the knob during the animation still reaches anydeck.
3. Status screen, 5 minutes without touching: dark. A key wakes it.
4. Mac to sleep: display off. Mac wakes: display back with its picture. A key on the sleeping Mac: does
   the Mac wake? (needs macOS to allow it - not known yet)
5. anydeck sets brightness 0: dark; above 0: back with its picture. The panel
   takes pictures while it sleeps (ST7789 datasheet: memory and interface
   keep working) - check that a picture sent while dark is there on wake.

## Not done, possible next

- Light sleep while the computer sleeps would save more; it may stop the USB
  peripheral, so it needs measuring on the device first.
- The boot screen's accent is anydeck's orange, baked into the pictures; a
  device-chosen accent means rendering them again with another colour.
