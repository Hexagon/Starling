#!/usr/bin/env python3
"""A small CHIP-8 assembler:  python tools/asm.py GAME.asm GAME.ch8"""
import re
import sys

REG = r"V([0-9A-F])"
FORMS = [(re.compile(form.replace("Vx", REG).replace("Vy", REG).replace("n", r"([^,\[\]]+)")
                     .replace(" ", r"\s+", 1).replace(", ", r"\s*,\s*") + "$", re.I), code)
         for form, code in [
    ("CLS", "00E0"), ("RET", "00EE"),
    ("JP V0, n", "Baaa"), ("JP n", "1aaa"), ("CALL n", "2aaa"),
    ("SE Vx, Vy", "5xy0"), ("SE Vx, n", "3xbb"),
    ("SNE Vx, Vy", "9xy0"), ("SNE Vx, n", "4xbb"),
    ("LD I, n", "Aaaa"), ("LD Vx, Vy", "8xy0"), ("LD Vx, DT", "Fx07"), ("LD Vx, K", "Fx0A"),
    (r"LD Vx, \[I\]", "Fx65"), (r"LD \[I\], Vx", "Fx55"), ("LD DT, Vx", "Fx15"),
    ("LD ST, Vx", "Fx18"), ("LD F, Vx", "Fx29"), ("LD B, Vx", "Fx33"), ("LD Vx, n", "6xbb"),
    ("OR Vx, Vy", "8xy1"), ("AND Vx, Vy", "8xy2"), ("XOR Vx, Vy", "8xy3"),
    ("ADD I, Vx", "Fx1E"), ("ADD Vx, Vy", "8xy4"), ("ADD Vx, n", "7xbb"),
    ("SUB Vx, Vy", "8xy5"), ("SHR Vx, Vy", "8xy6"), ("SUBN Vx, Vy", "8xy7"),
    ("SHL Vx, Vy", "8xyE"), ("RND Vx, n", "Cxbb"), ("DRW Vx, Vy, n", "Dxyd"),
    ("SKP Vx", "Ex9E"), ("SKNP Vx", "ExA1")]]


def assemble(text):
    lines, labels, at = [], {}, 0x200
    for number, line in enumerate(text.splitlines(), 1):
        line = line.split(";")[0].strip()
        while found := re.match(r"(\w+):\s*", line):
            labels[found[1]] = at
            line = line[found.end():]
        if line:
            lines.append((number, line))
            at += len(line[3:].split(",")) if line.upper().startswith("DB ") else 2

    def value(word, most):
        word = word.strip()
        n = labels[word] if word in labels else int(word, 0)
        if not 0 <= n <= most:
            raise ValueError(f"{word} is too big")
        return n

    out = bytearray()
    for number, line in lines:
        try:
            if line.upper().startswith("DB "):
                out += bytes(value(word, 255) for word in line[3:].split(","))
                continue
            for form, code in FORMS:
                if found := form.match(line):
                    break
            else:
                raise ValueError("unknown instruction")
            args = list(found.groups())
            if "Fx" in code or "x" in code:
                code = code.replace("x", args.pop(0))
            if "y" in code:
                code = code.replace("y", args.pop(0))
            for mark, most in (("aaa", 0xFFF), ("bb", 0xFF), ("d", 0xF)):
                if mark in code:
                    code = code.replace(mark, f"{value(args.pop(0), most):0{len(mark)}X}")
            out += bytes.fromhex(code)
        except ValueError as error:
            sys.exit(f"line {number}: {line}: {error}")
    return bytes(out)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    with open(sys.argv[1], encoding="utf-8") as source:
        made = assemble(source.read())
    with open(sys.argv[2], "wb") as target:
        target.write(made)
