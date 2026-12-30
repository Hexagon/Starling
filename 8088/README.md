# 8088-PC

Under arbete: en liten PC som körs inuti Starling-16.

## Läget

- [x] 8088-kärna i C (`src/`)
- [x] Test mot 8086:an i Hemulator (`tests/compare`)
- [x] Mätning av farten (`benchmark/`)
- [ ] Översättare från 8088-kod till 68000-kod
- [ ] Textskärm, BIOS och tangentbord på skärmen
- [ ] Diskett, och till sist DOS

## Fart

En testslinga med 7,2 instruktioner per varv, uppmätt i Starling-16:

| Metod | Instruktioner per sekund |
| --- | --- |
| Tolken i C (`-O3`) | ca 20 000 |
| Samma slinga översatt till 68000 för hand | ca 517 000 |

En riktig 8088 på 4,77 MHz gör uppskattningsvis 300 000–350 000 på samma slinga. Tolken räcker alltså inte, men översatt kod kan nå full fart. Slingan är gynnsam: flaggor, segmentbyten och avbrott gör riktig kod långsammare.

Planen: ROM:en får en översättare som gör om kod blockvis och sparar den i RAM. Tolken tar det ovanliga och är facit i testerna.

## Bygga och testa

`tests/compare` behöver Rust, GCC och Hemulator utcheckad bredvid det här repot. Kör `cargo run --release -- 5000` i mappen.

För 68000 används `m68k-linux-gnu-gcc` och filerna från `starling new`. GCC slår gärna ihop två bytes till ett 16-bitarsord, och det stoppar en 68000 på udda adresser. Därför är `BYTE` i `cpu.c` `volatile`.

## Kända begränsningar

- Ett 16-bitarsord på offset `FFFF` går vidare till nästa segment i stället för att börja om.
- `TF` (stega en instruktion i taget) görs inte.
