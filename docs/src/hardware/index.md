---
title: "Hardware reference"
description: "The hardware of the Starling-16: its chips, its memory map, and a reference for each chip."
has_children: true
nav_order: 5
aliases: [/references/, /guides/starling-16-machine/]
---

# Hardware Reference

The console never existed, but all of its chips did. Hemulator emulates them as in the [PC Engine](https://github.com/Hexagon/hemulator/blob/main/docs/src/user/systems/pc-engine.md) and the [Mega Drive](https://github.com/Hexagon/hemulator/blob/main/docs/src/user/systems/mega-drive.md), so a game runs as it would on such a machine. Nobody has built one yet.

## The Chips

| Part | What |
| --- | --- |
| Processor | 68000 at 10.74 MHz ([reference](68000.md)) |
| RAM | 256 KB |
| Video | Two HuC6270 with 64 KB each ([reference](huc6270.md)), a HuC6202 that puts their pictures over each other, and a HuC6260 with 512 colors |
| Sound | The sound generator of the HuC6280: six voices, two with noise ([reference](huc6280.md)) |
| Saves | EEPROM with 8 KB, as the 24C65 ([reference](storage-chips.md)) |
| Cartridge | ROM of up to 4 MB |
| Pads | Two, with the buttons of the SNES pad |

## Memory Map

| Address | |
| --- | --- |
| `$000000`-`$3FFFFF` | ROM |
| `$800000`, `$800002` | First HuC6270: register number and status, data |
| `$800010`, `$800012` | Second HuC6270 |
| `$800021`-`$80002D` | HuC6202, a register on every odd address |
| `$800041`-`$80004B` | HuC6260, the same way |
| `$800061`-`$800073` | Sound generator, the same way |
| `$800080`, `$800082` | Pads. From bit 15: B, Y, Select, Start, up, down, left, right, A, X, L, R |
| `$800091` | EEPROM: bit 0 is the data line and bit 1 the clock |
| `$8000C1` | Page of 256 KB where the ROM starts after the instruction `RESET` |
| `$800100`-`$8001FF` | Data of the first HuC6270 again, for `MOVEM` |
| `$800200`-`$8002FF` | Data of the second HuC6270 again |
| `$FC0000`-`$FFFFFF` | RAM |

An access takes four clocks. The first HuC6270 interrupts on level 6 and the second one on level 4, with autovectors. The buttons are read once in every frame.

A program that does not use the library has the whole machine for itself: a ROM only needs the vectors of the 68000 at its start, and `STARLING` at address `$100`. A title of up to 32 letters can be at `$110`.

What the library of Lua and C keeps in memory is in [Games in C](../make/c.md#what-the-library-uses).

## References for Each Chip

These pages are from [Hemulator](https://github.com/Hexagon/hemulator), under the [MIT license](https://github.com/Oliodh/Starling/blob/main/docs/LICENSE). They tell how it emulates each chip.

- [68000](68000.md): the processor
- [HuC6270, HuC6260 and HuC6202](huc6270.md): video
- [HuC6280](huc6280.md): the sound generator is a part of this processor
- [Storage chips](storage-chips.md): the EEPROM for saves
