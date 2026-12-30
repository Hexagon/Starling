# Needs GCC for the 68000, nasm and Python 3
CROSS ?= m68k-linux-gnu-
# GCC joins two bytes to a word, and the 68000 stops at words on odd addresses.
NO_JOIN = -mstrict-align -fno-store-merging -fdisable-tree-bswap
CFLAGS = -m68000 -O2 -Wall -Wextra -DTRANSLATE -ffreestanding -fno-builtin -fomit-frame-pointer -fno-strict-aliasing \
	$(NO_JOIN)
OBJECTS = build/start.o build/enter.o build/disk.o build/main.o build/pc.o build/cpu.o build/translate.o

../roms/pc8088.s16: $(OBJECTS) console/rom.ld
	$(CROSS)gcc -m68000 -nostdlib -Wl,--build-id=none,--no-warn-rwx-segments -T console/rom.ld -o build/pc.elf $(OBJECTS)
	$(CROSS)objcopy -O binary build/pc.elf $@

build/disk.img: tools/disk.py $(wildcard dos/*.asm programs/*) | build
	python3 tools/disk.py $@
src/bios.h: bios/bios.asm tools/header.py | build
	nasm -f bin $< -o build/bios.bin
	python3 tools/header.py build/bios.bin $@
TESTS = $(subst cpu.o,testcpu.o,$(subst main.o,selftest.o,$(OBJECTS)))
build/test.rom: $(TESTS)
	$(CROSS)gcc -m68000 -nostdlib -Wl,--build-id=none,--no-warn-rwx-segments -T console/rom.ld -o build/test.elf $(TESTS)
	$(CROSS)objcopy -O binary build/test.elf $@
build/testcpu.o: src/cpu.c src/cpu.h | build
	$(CROSS)gcc $(CFLAGS) -DTEST -c -o $@ $<
build/selftest.o: console/main.c tests/translator.c src/cpu.h | build
	$(CROSS)gcc $(CFLAGS) -DSELFTEST -c -o $@ $<
build/%.o: console/%.c src/pc.h src/cpu.h console/font.h | build
	$(CROSS)gcc $(CFLAGS) -c -o $@ $<
build/cpu.o: CFLAGS += -O3
build/%.o: src/%.c src/pc.h src/cpu.h src/bios.h | build
	$(CROSS)gcc $(CFLAGS) -c -o $@ $<
build/disk.o: console/disk.s build/disk.img
	$(CROSS)gcc -m68000 -Ibuild -Wa,-Ibuild -c -o $@ $<
build/%.o: console/%.s | build
	$(CROSS)gcc -m68000 -c -o $@ $<
build:
	mkdir -p build
clean:
	rm -rf build
.PHONY: clean
