# CHIP-8

En CHIP-8-emulator som körs *inuti* [Starling-16](https://hemulator.56k.guru/user/systems/starling-16/), den påhittade 16-bitarskonsolen i [Hemulator](https://github.com/Hexagon/hemulator). Den är skriven i Starling-16 Lua.

## Kör

Öppna `roms/chip8.s16` (i repots rot) i Hemulator, med **Ctrl+O** eller genom att dra in filen i fönstret. Två program följer med:

- **Chicken**: fånga majsen med hönan. Styr med vänster och höger.
- **Opcode test**: visar `OK`, eller numret på det första testet som misslyckas.

| Knapp | Gör |
| --- | --- |
| Start | Tillbaka till menyn |
| Select | Börja om |
| L + R | Paus |

## Lägg till egna spel

1. Lägg `.ch8`-filer i `chip8/roms/`.
2. Kör i mappen `chip8`: `python tools/build.py`. Det behövs bara Python 3.
3. Öppna den nya `../roms/chip8.s16`.

Inställningar per spel finns i `roms/games.json`. Alla är frivilliga:

```json
{
  "pong.ch8": {
    "title": "Pong",
    "speed": 10,
    "vip": false,
    "keys": {"up": "1", "down": "4", "p2up": "C", "p2down": "D"}
  }
}
```

- `speed`: instruktioner per bildruta (60 bildrutor i sekunden). 10 är normalt.
- `vip`: `true` för gamla spel som väntar sig att `8XY6`/`8XYE` läser VY, att `FX55`/`FX65` flyttar I och att `8XY1`–`8XY3` nollställer VF.
- `keys`: vilken CHIP-8-tangent (0–F) varje knapp är.

| Spelare 1 | up | down | left | right | a | b | x | y | l | r |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Tangent | 5 | 8 | 7 | 9 | 6 | 4 | 1 | 2 | 3 | A |

| Spelare 2 | p2up | p2down | p2left | p2right | p2a | p2b |
| --- | --- | --- | --- | --- | --- | --- |
| Tangent | C | D | B | E | F | 0 |

## Skriv ett eget CHIP-8-spel

`roms/chicken.asm` är ett exempel. Gör om det till en ROM med:

```
python tools/asm.py roms/chicken.asm roms/chicken.ch8
```

## Hur det fungerar

- Starling-16 Lua kan inte läsa filer, så varje ROM blir en **karta** där bild 1–15 är de hexadecimala siffrorna 1–F. `mget` läser tillbaka dem.
- Språket har inga bitoperationer, så AND, OR och XOR slås upp i en tabell med 256 värden.
- 2 × 2 CHIP-8-punkter blir en ruta på 8 × 8 punkter. Det finns bara 16 sådana rutor, och bara de som har ändrats ritas om.

## Begränsningar

- Bara vanlig CHIP-8 (64 × 32), inte SUPER-CHIP eller XO-CHIP.
- Program som ritar stora sprites hela tiden går långsammare än de ska.
- `FX0A` reagerar när tangenten trycks ner, inte när den släpps.
