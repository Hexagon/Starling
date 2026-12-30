#!/usr/bin/env python3
"""Makes the floppy disk: links IO.SYS and puts DOS and the programs on 360 KB.

  python tools/disk.py OUT.img [more files...]        needs nasm
"""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DOS = ROOT / "dos/microsoft"
SECTORS, PER_CLUSTER, FAT_SECTORS, FILES = 720, 2, 2, 112
DATA = 1 + 2 * FAT_SECTORS + FILES // 16
DATE = (2026 - 1980) << 9 | 12 << 5 | 30


def nasm(path):
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder) / "out"
        subprocess.run(["nasm", "-f", "bin", str(path), "-o", str(out)], check=True)
        return out.read_bytes()


class Module:
    """An object file with one segment, as those of SYSINIT are"""

    def __init__(self, path):
        data = path.read_bytes()
        self.externals, self.publics, self.fixups = [""], {}, []
        self.code = bytearray()
        at = 0
        while True:
            kind, size = data[at], struct.unpack_from("<H", data, at + 1)[0]
            body = data[at + 3:at + 2 + size]
            at += 3 + size
            if kind == 0x98:
                self.code = bytearray(struct.unpack_from("<H", body, 1)[0])
            elif kind == 0x8C:
                p = 0
                while p < len(body):
                    self.externals.append(body[p + 1:p + 1 + body[p]].decode())
                    p += body[p] + 2
            elif kind == 0x90:
                p = 2
                while p < len(body):
                    end = p + 1 + body[p]
                    self.publics[body[p + 1:end].decode()] = struct.unpack_from("<H", body, end)[0]
                    p = end + 3
            elif kind == 0xA0:
                self.base = struct.unpack_from("<H", body, 1)[0]
                self.code[self.base:self.base + len(body) - 3] = body[3:]
                self.places = None
            elif kind == 0xA2:
                self.base = struct.unpack_from("<H", body, 1)[0]
                p = 3
                out = b""
                # Links count in the packed data, so remember where its bytes go.
                self.places = {}
                while p < len(body):
                    if struct.unpack_from("<H", body, p + 2)[0] == 0:
                        for n in range(body[p + 4]):
                            self.places[p + 5 + n - 3] = len(out) + n
                    made, p = self.repeated(body, p)
                    out += made
                self.code[self.base:self.base + len(out)] = out
            elif kind == 0x9C:
                self.fixup(body)
            elif kind == 0x8A:
                return

    def repeated(self, body, p):
        count, blocks = struct.unpack_from("<HH", body, p)
        p += 4
        if blocks == 0:
            return body[p + 1:p + 1 + body[p]] * count, p + 1 + body[p]
        out = b""
        for _ in range(blocks):
            made, p = self.repeated(body, p)
            out += made
        return out * count, p

    def fixup(self, body):
        p = 0
        while p < len(body):
            first, low, how = body[p:p + 3]
            assert first & 0x80 and how & 0x88 == 0, "a kind of link that is not known"
            p += 3
            if (how >> 4 & 7) < 3:
                p += 1
            target = body[p]
            p += 1
            offset = 0
            if not how & 4:
                offset = struct.unpack_from("<H", body, p)[0]
                p += 2
            at = (first & 3) << 8 | low
            if self.places is not None:
                at = self.places[at]
            self.fixups.append((self.base + at,
                                first >> 2 & 15, bool(first & 0x40), how & 3, target, offset))


def io_sys():
    io = bytearray(nasm(ROOT / "dos/io.asm"))
    io += bytes(-len(io) % 16)
    segment = 0x70 + len(io) // 16
    modules = [Module(DOS / "SYSINIT.OBJ"), Module(DOS / "SYSIMES.OBJ")]
    code, names, starts = bytearray(), {}, []
    for module in modules:
        starts.append(len(code))
        names.update({name: (segment, len(code) + at) for name, at in module.publics.items()})
        code += module.code
    names["RE_INIT"] = (0x70, struct.unpack_from("<H", io, 4)[0])
    for start, module in zip(starts, modules):
        for at, kind, is_absolute, method, target, offset in module.fixups:
            where = start + at
            seg, value = names[module.externals[target]] if method == 2 else (segment, start)
            value += offset + struct.unpack_from("<H", code, where)[0]
            if not is_absolute:
                value -= where + 2
            if kind in (1, 3, 5):
                struct.pack_into("<H", code, where, value & 0xFFFF)
            if kind == 3:
                struct.pack_into("<H", code, where + 2, seg)
            if kind == 2:
                struct.pack_into("<H", code, where, seg)
            assert kind in (1, 2, 3, 5), kind
    made = io + code
    made += bytes(-len(made) % 1024)
    offsets = [names[name][1] for name in ("CURRENT_DOS_LOCATION", "FINAL_DOS_LOCATION", "DEVICE_LIST", "MEMORY_SIZE")]
    struct.pack_into("<7H", made, 8, names["SYSINIT"][1], segment, *offsets, 0x70 + len(made) // 16)
    return bytes(made)


def disk(files):
    boot = bytearray(nasm(ROOT / "dos/boot.asm"))
    fat, root, data = [0xFFD, 0xFFF], b"", b""
    for name, content in files:
        clusters = max(1, -(-len(content) // 1024)) if content else 0
        first = len(fat) if clusters else 0
        fat += [first + n + 1 for n in range(clusters - 1)] + [0xFFF] * (clusters > 0)
        data += content + bytes(clusters * 1024 - len(content))
        stem, _, kind = name.upper().partition(".")
        # Hidden system files
        look = 0x27 if name in ("IO.SYS", "MSDOS.SYS") else 0x20
        root += struct.pack("<8s3sB10sHHHI", stem.ljust(8).encode(), kind.ljust(3).encode(), look,
                            b"", 12 << 11, DATE, first, len(content))
    system = sum(-(-len(content) // 1024) * 2 for _, content in files[:2])
    struct.pack_into("<HH", boot, 0x1E, system, DATA)
    packed = bytearray()
    fat += [0] * (len(fat) & 1)
    for a, b in zip(fat[::2], fat[1::2]):
        packed += bytes([a & 255, a >> 8 | (b & 15) << 4, b >> 4])
    size = 512 * FAT_SECTORS
    assert len(packed) <= size and len(root) <= FILES * 32 and len(data) <= (SECTORS - DATA) * 512, "the disk is full"
    table = bytes(packed) + bytes(size - len(packed))
    image = bytes(boot) + table * 2 + root + bytes(FILES * 32 - len(root)) + data
    return image + b"\xF6" * (SECTORS * 512 - len(image))


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    files = [("IO.SYS", io_sys())]
    for name in ("MSDOS.SYS", "COMMAND.COM", "DEBUG.COM", "EDLIN.COM", "CHKDSK.COM", "MORE.COM",
                 "FIND.EXE", "SORT.EXE", "FC.EXE"):
        files.append((name, (DOS / name).read_bytes()))
    for path in sorted((ROOT / "programs").glob("*.asm")):
        files.append((path.stem.upper() + ".COM", nasm(path)))
    for path in sorted((ROOT / "programs").glob("*.[bs][ay][ts]")):
        files.append((path.name.upper(), path.read_bytes().replace(b"\r", b"").replace(b"\n", b"\r\n")))
    files += [(Path(path).name.upper(), Path(path).read_bytes()) for path in sys.argv[2:]]
    Path(sys.argv[1]).write_bytes(disk(files))
    print(f"{sys.argv[1]} with {len(files)} files")


if __name__ == "__main__":
    main()
