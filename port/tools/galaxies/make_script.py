#!/usr/bin/env python3
"""Writes a dq9 --input-script from run_scripted.py-style events.

    make_script.py OUT EVENT [EVENT ...]     (BTN[+BTN]:start:end, PEN:s:e:x:y, MOVE/AIM:s:e:x:y)
"""
import sys
from run_scripted import BUTTONS

rows = {}
for event in sys.argv[2:]:
    parts = event.split(":")
    kind, start, end = parts[0], int(parts[1]), int(parts[2])
    for frame in range(start, end):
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
with open(sys.argv[1], "w") as out:
    out.write("".join(f"{f} " + " ".join(map(str, rows[f])) + "\n" for f in sorted(rows)))
