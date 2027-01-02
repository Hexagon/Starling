---
title: "Hardware and C"
description: "The hardware of the Starling-16, its memory map, and games in C."
parent: "Make games"
nav_order: 4
---

# The Starling-16 Inside

The console never existed, but all of its chips did. Hemulator emulates them as in the [PC Engine](https://github.com/Hexagon/hemulator/blob/main/docs/src/user/systems/pc-engine.md) and the [Mega Drive](https://github.com/Hexagon/hemulator/blob/main/docs/src/user/systems/mega-drive.md), so a game runs as it would on such a machine. Nobody has built one yet.

## The Chips

| Part | What |
| --- | --- |
| Processor | 68000 at 14.32 MHz ([reference](../references/68000.md)) |
| RAM | 512 KiB |
| Video | Two HuC6270 with 64 KB each ([reference](../references/huc6270.md)), a HuC6202 that puts their pictures over each other, and a HuC6260 with 512 colors |
| Graphics coprocessor | GSU-1 at 21.48 MHz, 64 KiB private RAM |
| Sample audio | SPC700 + S-DSP, 64 KiB audio RAM, 8 BRR voices |
| Sound | The sound generator of the HuC6280: six voices, two with noise ([reference](../references/huc6280.md)) |
| Saves | EEPROM with 8 KB, as the 24C65 ([reference](../references/storage-chips.md)) |
| Cartridge | ROM of up to 4 MB |
| Pads | Four, with the buttons of the SNES pad; optional relative mouse |

![Dream Machine architecture](/img/dream-architecture.svg)

The master clock is 21.47727 MHz; the CPU runs at two thirds of it. The GSU executes uploaded programs in private RAM; the CPU copies tiles to the VDCs once the GSU stops. No direct GSU-to-VDC or cartridge-ROM bus is emulated.

## Performance goals

![Original proposal: 20 FPS measured, 30 calculated and 60 estimated for a simple 20-face solid](/img/dream-performance.svg)

These figures come from the [original proposal](https://github.com/Oliodh/Starling/issues/1#issuecomment-8232445053), not from a new benchmark of this implementation. The faster CPU grants one third more CPU clocks per video frame; realized graphics throughput depends on the program and CPU-mediated VDC transfer.

## Memory Map

| Address | |
| --- | --- |
| `$000000`-`$3FFFFF` | ROM |
| `$400000`–`$5FFFFF` | Reserved cartridge expansion; open bus |
| `$600000`–`$6003FF` | Native GSU byte registers |
| `$600400`, `$600402`, `$600404` | Dream ID D001, capability mask 000F, expansion ID FFFF (none) |
| `$600406`, `$600408`, `$60040A` | Mouse signed frame deltas X/Y, buttons; write low byte 1 to enable |
| `$600411`, `$600413`, `$600415`, `$600417` | SPC700 ports 0–3 |
| `$610000`–`$61FFFF` | GSU private RAM (host access while stopped) |
| `$800000`, `$800002` | First HuC6270: register number and status, data |
| `$800010`, `$800012` | Second HuC6270 |
| `$800021`-`$80002D` | HuC6202, a register on every odd address |
| `$800041`-`$80004B` | HuC6260, the same way |
| `$800061`-`$800073` | Sound generator, the same way |
| `$800080`, `$800082`, `$800084`, `$800086` | Pads. From bit 15: B, Y, Select, Start, up, down, left, right, A, X, L, R |
| `$800091` | EEPROM: bit 0 is the data line and bit 1 the clock |
| `$8000C1` | Page of 256 KB where the ROM starts after the instruction `RESET` |
| `$800100`-`$8001FF` | Data of the first HuC6270 again, for `MOVEM` |
| `$800200`-`$8002FF` | Data of the second HuC6270 again |
| `$F80000`-`$FFFFFF` | RAM |

An ordinary access takes four CPU clocks (six master ticks). The first HuC6270 interrupts on level 6 and the second one on level 4, with autovectors. GSU uses level 3 (read SFR high byte to acknowledge); level 2 is reserved for expansion. The buttons are read once in every frame.

A program that does not use the library has the whole machine for itself: a ROM only needs the vectors of the 68000 at its start, and `STARLING` at address `$100`. A title of up to 32 letters can be at `$110`. New ROMs use `DRM1` at $108 and a big-endian capability mask at $10C (bits 0–3 as above); the remaining two bytes are reserved. Unknown requirements are rejected. Legacy headers are accepted. Old timing-sensitive software may behave differently. Page switching still uses 256 KiB pages.

The expansion interface is reserved, not an implemented expansion chip. The mouse is a latched relative interface rather than a serial SNES wire implementation.

### Custom interrupts and geometry

Native IRQ2 (expansion) and IRQ3 (GSU) have library trampolines, wrapping counters
and optional immediate callbacks. The game header contains pointers to `irq2()`
and `irq3()` at $010034 and $010038, respectively (zero when absent). These deferred
callbacks run before the next game update. For C, `irq_native(3, handler)` registers
a normal, short C routine called synchronously by the interrupt trampoline; pass 0
to remove it. Video IRQ4 and IRQ6 remain under library control. The GSU interrupt
is acknowledged before a native callback executes; level 2 needs acknowledgement
by any future cartridge device's native handler.

The native 4bpp triangle canvas is 256 × 192, with tile number
`column * 24 + row` and 32 bytes per tile, in private RAM $0000–$5FFF. The CPU
generates clipped scanline endpoints and native PLOT/LOOP code starting at $8000.
`gsu_present` transfers finished tiles across the real system bus. The normal
`triangle` and fixed-point rotation functions are CPU operations. See the
[Lua guide](starling-16-lua.md) for all calls.

## What the Library Uses

A game in Lua, and one in C that uses the library, has this in memory:

| Address | |
| --- | --- |
| `$000200` | A jump to each function of the library |
| `$010000` | The game |
| `$F80000`-`$FEF3FF` | Variables in C, tables and texts |
| `$FEF400`-`$FFDFFF` | The library, and the variables of a game in Lua |
| `$FFE000`-`$FFFFFF` | Stack |

The first HuC6270 shows the drawings and the last 64 sprites. The second one shows the map and the other sprites. After `behind`, the map is on the first one and the drawings on the second one. The chip with the drawings interrupts where a strip begins. If there are layers, they are its sprites, and the first one shows the other sprites, up to 64.

## The Program `starling`

It is made from the source of Hemulator, with [Rust](https://rust-lang.org): `cargo install --path crates/systems/starling`.

| Command | |
| --- | --- |
| `starling build game.s16 game.rom` | Make a ROM of a game in Lua |
| `starling new folder` | Make a project for a game in C |
| `starling art art.s16 art.s` | Make assembly of pictures, maps and tunes |

Hemulator opens ROMs if their name ends with `.s16`, too.

## Games in C

You need GCC for the 68000, such as `m68k-elf-gcc` or `m68k-linux-gnu-gcc`, and `make`.

1. `starling new mygame` makes a folder with a small game.
2. `make` in that folder makes `game.rom` (or `make CROSS=m68k-linux-gnu-` for the Linux cross compiler).
3. Rename it to `game.s16` and open it in Hemulator.

> GCC 14.2 (m68k-linux-gnu, -m68000) was used to compile and run the starter kit and an IRQ/geometry ROM in Hemulator. Other versions of GCC and real hardware remain unverified. Please [report](https://github.com/Hexagon/hemulator/issues) what does not work.

The functions are the same as in [Lua](starling-16-lua.md), with these differences:

| Lua | C |
| --- | --- |
| `spr(1, x, y)` | `spr(1, x, y, 0, 0, 0, 1, 1);` All values have to be given |
| `print("HI", 8, 8)` | `print("HI", 8, 8, 7, 1, NONE);` |
| `btn("left")` | `btn(LEFT, 1)` |
| `btn("a")` | `btn(BUTTON_A, 1)` |
| `sfx("coin")` | `sfx(SOUND_COIN, 5);` |
| `tone(0, "A4")` | `tone(0, 440, 10, SQUARE, FIXED(0.5));` |
| `image("hills")` | `image(&hills, 0, 0);` |
| `layer("trees", x, 80)` | `layer(&trees, x, 80, 0);` |
| `x = 1.5` | `fixed x = FIXED(1.5);` |
| `x * y` with fractions | `fixed_mul(x, y)` |
| `x / y` with fractions | `fixed_div(x, y)` |
| `flr(rnd(6))` | `rnd(FIXED(6)) >> 16` |

`fixed` is a number with 16 bits behind the point. Pictures, images, layers, maps and tunes are in `art.s16`, written as in Lua. A map, image, layer or tune has its name in C as well: `extern const char tune[];`, `extern const struct image hills;` and `extern const struct layer trees;`.


A native C IRQ callback can record an event immediately, while the named deferred
hook can safely call the drawing and audio library:

```c
#include "starling.h"

static volatile int completed;
static void gsu_done(void) { completed++; }

void irq3(void) {
    print("GSU DONE", 8, 8, 7, 1, NONE);
}

void init(void) {
    irq_native(3, gsu_done);
    gsu_clear(40, 40);
    gsu_triangle(0, 0, 32, 0, 0, 32, 9);
    gsu_present(104, 80, 40, 40, 0);
    irq_native(3, 0);
}

void update(void) {}
void draw(void) {}
```
