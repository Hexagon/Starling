#!/usr/bin/env python3
"""Makes src/bios.h of the assembled BIOS:  python tools/header.py BIOS.bin OUT.h"""
import sys
from pathlib import Path

data = Path(sys.argv[1]).read_bytes()
listing = data.index(bytes([0xCF, 2, 0x25, 2, 9, 0x2A])) + 11
listing += listing & 1
rows = [", ".join(map(str, data[n:n + 24])) for n in range(0, len(data), 24)]
Path(sys.argv[2]).write_text(
    f"/* Made by tools/header.py from bios/bios.asm */\n#define BIOS_VECTORS {listing}\n"
    "static const u8 bios_rom[8192] = {\n" + ",\n".join(rows) + "\n};\n")
