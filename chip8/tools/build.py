#!/usr/bin/env python3
"""Puts CHIP-8 games and the emulator into one file for the Starling-16.

  python tools/build.py                 all of roms/*.ch8 -> ../roms/chip8.s16
  python tools/build.py A.ch8 B.ch8     only these
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUTTONS = ("up down left right a b x y l r "
           "p2up p2down p2left p2right p2a p2b").split()
KEYS = dict(zip(BUTTONS, "5879641" "23ACDBEF0"))
MOST = 4096 - 0x200


def settings(path):
    file = path.parent / "games.json"
    data = json.loads(file.read_text(encoding="utf-8")) if file.exists() else {}
    return data.get(path.name, {})


def keys_of(path, own):
    unknown = set(own) - set(BUTTONS)
    if unknown:
        sys.exit(f"{path.name}: unknown buttons: {', '.join(sorted(unknown))}")
    try:
        numbers = [int(str({**KEYS, **own}[name]), 16) for name in BUTTONS]
    except ValueError:
        sys.exit(f"{path.name}: a key is one of 0 to F")
    if any(n > 15 for n in numbers):
        sys.exit(f"{path.name}: a key is one of 0 to F")
    return numbers


def build(paths):
    titles, choose, maps = [], [], []
    for n, path in enumerate(paths, 1):
        data = path.read_bytes()
        if not 0 < len(data) <= MOST:
            sys.exit(f"{path.name}: a CHIP-8 game has 1 to {MOST} bytes, not {len(data)}")
        own = settings(path)
        title = re.sub(r'[^ !#-\[\]-~]', "?", own.get("title", path.stem))[:26]
        titles.append(f'"{title}"')
        keys = ", ".join(map(str, keys_of(path, own.get("keys", {}))))
        choose.append(
            f"  if n == {n} then\n"
            f'    loadmap("g{n}")\n'
            f"    speed, vip = {int(own.get('speed', 10))}, {str(bool(own.get('vip'))).lower()}\n"
            f"    keys = {{{keys}}}\n"
            f"    return {len(data)}\n  end")
        text = data.hex().replace("0", ".")
        rows = [text[at:at + 128] for at in range(0, len(text), 128)]
        maps.append(f"@map g{n}\n" + "\n".join(rows) + "\n")
    parts = [(ROOT / "src/emulator.s16").read_text(encoding="utf-8")]
    parts.append("-- Made by tools/build.py " + "-" * 50 + "\n")
    parts.append("titles = {" + ", ".join(titles) + "}\n")
    parts.append("function choose_game(n)\n" + "\n".join(choose) + "\n  return 0\nend\n")
    for n in range(1, 16):
        parts.append(f"@tile {n:x} {n}")
    parts.append("")
    for n in range(1, 16):
        parts.append(f"@sprite {n}\n1\n")
    for n in range(16):
        dots = ["b" if n >> bit & 1 else "." for bit in range(4)]
        top, low = dots[0] * 4 + dots[1] * 4, dots[2] * 4 + dots[3] * 4
        parts.append(f"@image c{n}\n" + f"{top}\n" * 4 + f"{low}\n" * 4)
    return "\n".join(parts + maps)


if __name__ == "__main__":
    games = [Path(name) for name in sys.argv[1:]] or sorted((ROOT / "roms").glob("*.ch8"))
    if not games:
        sys.exit("there are no games in roms/")
    (ROOT.parent / "roms/chip8.s16").write_text(build(games), encoding="utf-8", newline="\n")
    print(f"chip8.s16 with {len(games)} game(s)")
