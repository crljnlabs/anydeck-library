#!/usr/bin/env python3
"""Turn a PlatformIO build into the file anydeck installs, named so that it is
found by itself - and, asked to, into a GitHub release.

    python3 tools/firmware_file.py                       # the only environment
    python3 tools/firmware_file.py -e supermini -o dist
    python3 tools/firmware_file.py --release             # needs the gh program

Run in your project's folder, after `pio run`. The names come from what the
firmware says about itself (ANYDECK_FIRMWARE, src/anydeck/Firmware.h):

    <device>_<board>_rev<revision>.bin      my-pad_s3-supermini_rev1.0.0.bin

A release holds one such file for each board. The firmware's version is the
release's tag, v1.2.0, not part of the name. Needs Python 3.9 and nothing else.
"""

from __future__ import annotations

import argparse
import re
import shutil
import subprocess
import sys
from pathlib import Path

# What PlatformIO's ESP32 platform (pioarduino) puts beside firmware.bin:
# bootloader, partition table and program in one file, for an empty board.
FULL_IMAGE = "firmware.factory.bin"
IDENTITY = re.compile(rb"ANYDECK-FIRMWARE\{device=([^;}]*);board=([^;}]*);revision=([^;}]*);version=([^;}]*)\}")


def identity(image: bytes) -> dict[str, str] | None:
    """What the firmware says about itself, or None when it says nothing."""
    found = IDENTITY.search(image)
    if found is None:
        return None
    return dict(zip(("device", "board", "revision", "version"), (part.decode("ascii", "replace") for part in found.groups())))


def file_name(said: dict[str, str]) -> str:
    parts = [said["device"], said["board"], f"rev{said['revision']}" if said["revision"] else ""]
    return "_".join(part for part in parts if part) + ".bin"


def builds(project: Path, environment: str | None) -> list[Path]:
    folder = project / ".pio" / "build"
    found = sorted(path.parent for path in folder.glob(f"{environment or '*'}/{FULL_IMAGE}"))
    if not found:
        sys.exit(f"error: no {FULL_IMAGE} under {folder} - run `pio run` first")
    return found


def main() -> None:
    parser = argparse.ArgumentParser(description="Name a build so that anydeck finds it, and publish it.")
    parser.add_argument("-p", "--project", type=Path, default=Path.cwd(), help="the PlatformIO project (default: here)")
    parser.add_argument("-e", "--environment", help="only this environment (default: every one that is built)")
    parser.add_argument("-o", "--output", type=Path, default=Path("dist"), help="where the files go (default: dist)")
    parser.add_argument("--release", action="store_true", help="make a GitHub release of them, with gh")
    args = parser.parse_args()

    args.output.mkdir(parents=True, exist_ok=True)
    written: list[Path] = []
    versions: set[str] = set()
    for build in builds(args.project, args.environment):
        said = identity((build / FULL_IMAGE).read_bytes())
        if said is None or not said["device"]:
            sys.exit(f"error: {build.name} does not say what it is - give the device .firmware = ANYDECK_FIRMWARE(...)")
        target = args.output / file_name(said)
        if target in written:
            sys.exit(f"error: two builds are called {target.name} - give them different boards or revisions")
        shutil.copy2(build / FULL_IMAGE, target)
        written.append(target)
        versions.add(said["version"])
        print(f"{target}  {said['version']}")

    if not args.release:
        return
    if len(versions) != 1 or not re.fullmatch(r"\d+\.\d+\.\d+", next(iter(versions))):
        sys.exit(f"error: a release needs one version like 1.2.0 in every file, found: {', '.join(sorted(versions)) or 'none'}")
    if shutil.which("gh") is None:
        sys.exit("error: the gh program is missing: https://cli.github.com")
    version = f"v{next(iter(versions))}"
    subprocess.run(["gh", "release", "create", version, *map(str, written), "--title", version, "--generate-notes"],
                   cwd=args.project, check=True)


if __name__ == "__main__":
    main()
