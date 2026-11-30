#!/usr/bin/env python3
"""Disassemble the extracted ARM9 main module (needs capstone from .venv).

    .venv/bin/python tools/galaxies/disasm.py ADDR LENGTH [--thumb]

ADDR is a guest address (hex, e.g. 02014844); literal-pool loads are annotated
with the value they load. Which mode a function uses is in
build/gen/arm9.manifest.json ("thumb").
"""

import struct
import sys
from pathlib import Path

import capstone

ARM9 = Path(__file__).resolve().parents[2] / "extracted/workspace/extract/arm9/arm9.bin"
BASE = 0x02000000


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    data = ARM9.read_bytes()
    thumb = "--thumb" in sys.argv
    md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB if thumb else capstone.CS_MODE_ARM)
    address = int(sys.argv[1], 16)
    end = address + int(sys.argv[2], 0)
    while address < end:
        offset = address - BASE
        ins = next(md.disasm(data[offset:offset + 4], address), None)
        if ins is None:
            width = 2 if thumb else 4
            print(f"{address:08x} .data {data[offset:offset + width].hex()}")
            address += width
            continue
        text = f"{ins.mnemonic} {ins.op_str}"
        if "[pc, #" in text:
            imm = int(text.split("#")[1].split("]")[0], 0)
            pc = (address + 4) & ~3 if thumb else address + 8
            text += " ; =%08x" % struct.unpack_from("<I", data, pc + imm - BASE)[0]
        print(f"{address:08x} {text}")
        address += ins.size
    return 0


if __name__ == "__main__":
    sys.exit(main())
