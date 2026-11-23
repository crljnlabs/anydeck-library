#!/usr/bin/env python3
# Checks that a firmware without a display carries no display code. Builds
# two examples with PlatformIO, then reads their symbols:
#
#   python3 test/slim/check_slim.py
#
# - Knobs has no display: none of the library's display code may be in it,
#   and of LovyanGFX only what it sets up at start for itself (its I2C
#   bookkeeping, 240 B of RAM) - not its drivers.
# - Keypad has one: the same symbols must be there, or the check would pass
#   on anything.
#
# Takes a few minutes. Needs PlatformIO (~/.platformio, or `pio` on the PATH)
# with the ESP32 toolchain that examples/platformio.ini installs.

import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

# The library's display code: what only a display needs.
LIBRARY = re.compile(
    r"anydeck::(Display::|detail::(DisplayHub|DisplayFeed|PaintedFeed|BootScreen|WaitingScreen|boot_art::))"
    # The e-paper's driver, GxEPD2: only where an EPaper is.
    r"|GxEPD2"
)
LOVYAN = re.compile(r"lgfx::")
# LovyanGFX's own start-up, in every build that compiles it: no drivers.
LOVYAN_ALLOWED_BYTES = 1024


def fail(message):
    print(f"FAIL  {message}")
    sys.exit(1)


def find_pio():
    pio = shutil.which("pio") or os.path.expanduser("~/.platformio/penv/bin/pio")
    if not os.path.exists(pio):
        fail("PlatformIO not found: neither `pio` on the PATH nor ~/.platformio/penv/bin/pio")
    return pio


def find_nm():
    found = glob.glob(os.path.expanduser("~/.platformio/packages/toolchain-xtensa*/bin/xtensa-*-elf-nm"))
    if not found:
        fail("no xtensa nm under ~/.platformio/packages - build an example once to install the toolchain")
    return found[0]


def build(pio, example, into):
    command = [
        pio, "ci", os.path.join(ROOT, "examples", example),
        "--lib", ROOT,
        "--project-conf", os.path.join(ROOT, "examples", "platformio.ini"),
        "--build-dir", into, "--keep-build-dir",
    ]
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout[-3000:], result.stderr[-3000:])
        fail(f"{example} does not build")
    # Under .pio, which glob's ** does not enter.
    elfs = [os.path.join(folder, "firmware.elf") for folder, _, files in os.walk(into) if "firmware.elf" in files]
    if not elfs:
        fail(f"{example} built, but no firmware.elf under {into}")
    return elfs[0]


def symbols(nm, elf):
    """(name, size, in RAM) for every symbol with a size."""
    output = subprocess.run([nm, "-S", "-C", elf], capture_output=True, text=True, check=True).stdout
    found = []
    for line in output.splitlines():
        parts = line.split(None, 3)
        if len(parts) < 4:
            continue
        found.append((parts[3], int(parts[1], 16), parts[2].lower() in "bd"))
    if len(found) < 1000:
        fail(f"only {len(found)} symbols in {elf} - nm read nothing useful")
    return found


def main():
    pio = find_pio()
    nm = find_nm()
    with tempfile.TemporaryDirectory() as work:
        print("building Knobs (no display) and Keypad (one display) ...")
        without = symbols(nm, build(pio, "Knobs", os.path.join(work, "knobs")))
        with_display = symbols(nm, build(pio, "Keypad", os.path.join(work, "keypad")))

    library = [name for name, _, _ in without if LIBRARY.search(name)]
    if library:
        fail("Knobs carries the library's display code:\n      " + "\n      ".join(library[:20]))
    print("ok    Knobs: none of the library's display code")

    lovyan = sum(size for name, size, _ in without if LOVYAN.search(name))
    if lovyan > LOVYAN_ALLOWED_BYTES:
        fail(f"Knobs carries {lovyan} B of LovyanGFX - more than its start-up")
    print(f"ok    Knobs: {lovyan} B of LovyanGFX, its start-up only")

    if not any(LIBRARY.search(name) for name, _, _ in with_display):
        fail("Keypad has no display code either - the check looks for the wrong names")
    if sum(size for name, size, _ in with_display if LOVYAN.search(name)) <= LOVYAN_ALLOWED_BYTES:
        fail("Keypad has no LovyanGFX driver - the check looks for the wrong names")
    print("ok    Keypad: the display code is there, so the check sees it")


if __name__ == "__main__":
    main()
