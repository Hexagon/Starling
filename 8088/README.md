# 8088 PC

Work in progress: a small PC that runs inside the Starling-16.

## Status

- [x] 8088 core in C (`src/`)
- [x] Test against the 8086 of Hemulator (`tests/compare`)
- [x] Speed measurement (`benchmark/`)
- [ ] Translator from 8088 code to 68000 code
- [ ] Text screen, BIOS and on-screen keyboard
- [ ] Floppy disk, and finally DOS

## Speed

A test loop with 7.2 instructions per round, measured in the Starling-16:

| Method | Instructions per second |
| --- | --- |
| Interpreter in C (`-O3`) | about 20,000 |
| The same loop translated to 68000 by hand | about 517,000 |

By our estimate, a real 8088 at 4.77 MHz does 300,000 to 350,000 in this loop. The interpreter is not enough, but translated code can reach full speed. This loop is an easy case: flags, segment changes and interrupts make real code slower.

The plan: a translator in the ROM converts code block by block and keeps it in RAM. The interpreter does what is rare, and is the reference in the tests.

## Build and test

`tests/compare` needs Rust, GCC and a checkout of Hemulator beside this repository. Run `cargo run --release -- 5000` in that folder.

For the 68000, use `m68k-linux-gnu-gcc` and the files in [`c-kit`](../c-kit). GCC joins two bytes into a 16-bit word, which stops a 68000 at odd addresses. That is why `BYTE` in `cpu.c` is `volatile`.

## Known limitations

- A 16-bit word at offset `FFFF` goes on into the next segment instead of wrapping around.
- `TF` (single step) does nothing.
