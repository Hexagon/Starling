---
title: "Compiler and code"
description: "Compiler and code of the Starling-16, as Hemulator emulates it."
parent: "Hardware references"
nav_order: 5
---
# Starling-16

A 16-bit console that never existed, made up from real chips of its time.

For players and people who make games:
- [The console](../console.md)
- [Make a game](../guides/starling-16-first-game.md)
- [The language](../guides/starling-16-lua.md)
- [The hardware, its memory map, and games in C](../guides/starling-16-machine.md)

This page is about the code.

## Parts

| Part | Where |
|---|---|
| Machine, mounts and save states | `src/system.rs` |
| Memory map | `src/bus.rs` |
| Processor and chips | `emu_core`: 68000, HuC6270, HuC6202, HuC6260, sound of the HuC6280, 24C65 |
| Compiler for games in Lua | `src/compiler/` |
| The library that every game calls | `src/library/`, in the same language |
| Start screen, without a cartridge | `src/start.s16` |
| Files for games in C | `src/kit/`, `src/compiler/kit.rs` |
| Command line program `starling` | `src/bin/starling.rs` |
| Programs of the guides, for the tests | `examples/` |

## The Compiler

A text file goes through these steps:

1. `cart.rs` separates the program from the pictures, maps, tunes and waves.
2. `lexer.rs` and `parser.rs` make a tree of it (`ast.rs`).
3. `types.rs` finds the type of every variable. There are no types at run time.
4. `codegen.rs` makes 68000 code, and `asm.rs` its bytes.
5. `start.rs` has the start of the ROM and the handlers of exceptions.

The library is compiled the same way, once, and is in every ROM. `layout.rs` has all the addresses that both sides know. `builtins.rs` has the functions of the library with their parameters. A new one goes there, into `src/library/` and into the [guide](../guides/starling-16-lua.md) here.

If a file has a mistake, the machine gets a ROM that shows the message, so the console itself never needs to know about files in Lua.

## Tests

`cargo test -p emu_starling`. The tests also run every program in `examples/`.

The regular tests do not require a cross compiler. The separate `dream_c_kit` test uses GCC for the 68000 to build and run the generated starter ROM and a geometry/interrupt ROM. It has passed with GCC 14.2 (`m68k-linux-gnu-`).

## Limitations

- The machine has not been built, and nothing here has run on real chips.
- The processor runs a whole instruction at a time, and accesses always take four clocks.

## Sources

See the references for the [68000](68000.md), [HuC6270](huc6270.md) and [HuC6280](huc6280.md). The compiler, the library and the games were written for Hemulator.
