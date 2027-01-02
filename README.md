# starling

Games, programs and documentation for the [Starling-16](docs/src/console.md), the made-up 16-bit console in [Hemulator](https://github.com/Hexagon/hemulator).

![Dream Machine architecture](docs/src/img/dream-architecture.svg)

Dream Machine: 14.32 MHz 68000, 512 KiB RAM, SuperGrafx video, GSU-1, SPC700/S-DSP, four pads and optional mouse. Requires a Hemulator build with Dream Machine support.

**Documentation: [starling.56k.guru](https://starling.56k.guru)**

**Want to make a game?** Copy [`template/game.s16`](template/game.s16) and read [Making games](docs/src/guides/making-games.md).

| Folder | What |
| --- | --- |
| [`roms/`](roms) | Finished programs, ready to open in Hemulator |
| [`template/`](template) | A start for your own game |
| [`examples/`](examples) | Example games, and four [finished games and a Dream Lab demo](docs/src/games/index.md) in `examples/games/` |
| [`docs/`](docs) | Guides, language reference and hardware specifications |
| [`c-kit/`](c-kit) | A project for games in C |
| [`chip8/`](chip8) | A CHIP-8 emulator, ready to play |
| [`8088/`](8088) | A PC with an 8088 that runs MS-DOS 2.0 |
