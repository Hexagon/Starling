---
title: "Home"
seo_title: "Starling: Games and Emulators for the Starling-16"
description: "Games, emulators and documentation for the Starling-16, a made-up 16-bit console."
nav_order: 1
---

<p align="center">
<img src="/img/icon.png" alt="" width="96" height="96">
</p>

# Starling

Games, emulators and documentation for the [Starling-16](console.md): a 16-bit console that never existed, made up for [Hemulator](https://hemulator.56k.guru) from real chips.

![Three games for the console: a platform game, a space shooter and a motorcycle game](/img/games.png)

**[Play the games](games/index.md)** | **[Make a game](guides/making-games.md)** | **[Get programs](programs/index.md)** | **[Language reference](guides/starling-16-lua.md)** | **[Hardware](guides/starling-16-machine.md)**

## Programs

| | |
| --- | --- |
| ![MS-DOS on the Starling-16](/img/pc-dos.png) | ![The chicken game in the CHIP-8 emulator](/img/chip8-chicken.png) |
| **[A PC with an 8088](programs/8088-pc.md)** that runs MS-DOS 2.0 | **[A CHIP-8 emulator](programs/chip-8.md)** with a chicken game |

## Make Your Own

A game is one text file. All you need is Hemulator and a text editor:

```lua
-- title: Hello
local x = 120

function update()
  if btn("left") then x -= 2 end
  if btn("right") then x += 2 end
end

function draw()
  spr(1, x, 100)
end

@sprite 1
..aaaa..
.aaaaaa.
aa1aa1aa
aaaaaaaa
a1aaaa1a
aa1111aa
.aaaaaa.
..aaaa..
```

Start with [your first game](guides/starling-16-first-game.md), or copy the [template](https://github.com/Oliodh/Starling/blob/main/template/game.s16).

## The Dream Machine

![Dream Machine architecture: CPU, memory, graphics, audio and input connected by the system bus](/img/dream-architecture.svg)

The [Dream Machine revision](guides/starling-16-machine.md) realizes the community [proposal](https://github.com/Oliodh/Starling/issues/1#issuecomment-8232445053). Try the native chips in [Dream Lab](games/index.md).

## The Console in Short

- 68000 processor at 14.32 MHz with 512 KiB of RAM
- 256 x 224 dots and 512 colors, 60 frames a second
- 128 sprites, a map that scrolls, and drawings with depth
- Six programmable PSG voices and eight sampled S-DSP voices
- GSU-1 graphics accelerator with 64 KiB of private RAM, four controllers and optional mouse
- Games in Lua or C
