---
title: "The console"
description: "Starling-16 is a made-up 16-bit console in Hemulator, built from real chips. Download games for it, or make your own."
nav_order: 2
---

# Starling-16

**Status**: Dream Machine revision (emulator preview)

A 16-bit console that never existed, made up for Hemulator from real chips of its time. There are [games](games/index.md) to download, and you can make your own.

## Files

`.s16`, either a game in Lua as plain text, or a ROM

## Games

Download one from the [games page](games/index.md) and open it in Hemulator with **Ctrl+O**: *Star Blaster*, *Brick Bounce*, *Pip's Big Jump* or *Night Torque*, a motorcycle game with three scrolling levels. Without a cartridge the console only shows a start screen.

## The Console

- 68000 processor at 14.32 MHz with 512 KiB of RAM
- 256x224 pixels, 512 colors, 60 frames per second
- Two video chips of the PC Engine family, with 64 sprites each
- GSU-1 at 21.48 MHz with 64 KiB private RAM
- Six PSG voices plus eight sampled S-DSP voices, SPC700 with 64 KiB audio RAM
- Four pads with the same buttons as that of the SNES, plus optional relative mouse
- Saves on the cartridge

![Dream Machine architecture](/img/dream-architecture.svg)

## Your Own Games

- **[Make a Starling-16 game](guides/starling-16-first-game.md)**, step by step
- **[Starling-16 Lua](guides/starling-16-lua.md)**, everything in the language
- **[Starling-16 hardware and C](guides/starling-16-machine.md)**

## Known Limitations

- Nobody has built the console yet, so games have only run in Hemulator
- The C kit is verified with GCC 14.2 for m68k-linux-gnu; the hardware has not been tested on physical chips
- Cartridge expansion is reserved; no expansion chip is implemented yet
- Games for the Starling-16 of version 0.0.51 and earlier may need changes, since the language is stricter now
