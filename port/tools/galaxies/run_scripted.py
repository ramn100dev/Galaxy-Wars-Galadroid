#!/usr/bin/env python3
"""Headless, scripted run of Geometry Wars: Galaxies with frame and RAM dumps.

    python tools/galaxies/run_scripted.py NAME FRAMES DUMPS [EVENT ...]

EVENT is one of
    BTN[+BTN]:start:end          held DS buttons (A B X Y L R START SELECT UP DOWN LEFT RIGHT)
    PEN:start:end:x:y            stylus on the bottom screen (0-255, 0-191)
    MOVE:start:end:mx:my         move stick in thousandths (-1000..1000, +y down)
    AIM:start:end:ax:ay          aim stick, same units

Unless NOBASE=1, a prefix walks a fresh save from boot into play. MODE=galaxies
(default): title -> profile -> name (X) -> confirm/save -> main menu -> Galaxies ->
ALPHA -> Trainer EIS -> drone -> play (running by frame ~4000). MODE=retro: main menu
-> Retro Evolved -> Play game (running by frame ~3100; many more enemy kinds).
Dumps (DUMPS like "4600,4650" or "4600-4700/10") land in ../work/runs/NAME with
the run's input script and log; EXTRA="--dump-ram" adds main RAM per dumped frame.
Everything written is derived from your own image and stays out of git.
"""

from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

PORT = Path(__file__).resolve().parents[2]
PROJECT = PORT.parent
BUTTONS = dict(A=1, B=2, SELECT=4, START=8, RIGHT=16, LEFT=32, UP=64, DOWN=128,
               R=256, L=512, X=1024, Y=2048)
PROFILE = "A:1300:1310 A:2000:2006 X:2100:2106 A:2300:2306 "
BASE = {
    "galaxies": (PROFILE + "A:2500:2506 A:2800:2806 A:3200:3206 A:3600:3606").split(),
    "retro": (PROFILE + "DOWN:2500:2506 DOWN:2600:2606 A:2700:2706 A:3000:3006").split(),
}


def main() -> int:
    if len(sys.argv) < 4:
        print(__doc__)
        return 2
    name, frames, dumps = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    events = ([] if os.environ.get("NOBASE") else BASE[os.environ.get("MODE", "galaxies")]) + sys.argv[4:]
    rows: dict[int, list[int]] = {}
    for event in events:
        parts = event.split(":")
        kind, start, end = parts[0], int(parts[1]), int(parts[2])
        for frame in range(start, min(end, frames)):
            row = rows.setdefault(frame, [0, -1, -1, 0, 0, 0, 0])
            if kind == "PEN":
                row[1], row[2] = int(parts[3]), int(parts[4])
            elif kind == "MOVE":
                row[3], row[4] = int(parts[3]), int(parts[4])
            elif kind == "AIM":
                row[5], row[6] = int(parts[3]), int(parts[4])
            else:
                for button in kind.split("+"):
                    row[0] |= BUTTONS[button]
    out = PROJECT / "work" / "runs" / name
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob("frame_*"):
        old.unlink()
    script = out / "input.txt"
    script.write_text("".join(f"{f} " + " ".join(map(str, rows[f])) + "\n" for f in sorted(rows)))
    save = out / "test.sav"
    if save.exists():
        save.unlink()  # every run starts from a fresh profile
    rom = next((PROJECT / "rom").glob("*.nds"))
    command = [str(PORT / "build/game/game/dq9"), "--rom", str(rom), "--save", str(save),
               "--abi-config", str(PORT / "build/gen/abi.ini"), "--headless",
               "--frames", str(frames), "--rtc-epoch", "1700000000",
               "--input-script", str(script), "--dump-frames", dumps, "--dump-dir", str(out)]
    command += os.environ.get("EXTRA", "").split()
    with open(out / "log.txt", "w") as log:
        result = subprocess.run(command, stdout=log, stderr=log)
    lines = (out / "log.txt").read_text(errors="replace").strip().splitlines()
    print(name, result.returncode, lines[-1] if lines else "")
    return result.returncode


if __name__ == "__main__":
    sys.exit(main())
