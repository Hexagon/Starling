/* Runs the PC here, with keys from the command line, and shows its screen:
   host DISK.img FRAMES [TEXT FRAMES]...   In TEXT, ~ is Enter and ^ is Esc. */
#include <stdio.h>
#include <stdlib.h>
#include "../src/pc.h"
u8 memory[MEM_SIZE];
static u8 image[1 << 22];
#ifndef SPEED
#define SPEED 6000
#endif
void code_changed(u32 a, u32 n) { (void)a; (void)n; }
static long frames;
static void frame(void) { pc_frame(); frames++; for (int i = 0; i < SPEED / 64 && !cpu.stop; i++) { pc_slice(); } }
static void show(void) {
    static const char *odd = "";
    (void)odd;
    printf("--- frame %ld, %d columns, cursor %04X\n", frames, columns, cursor_place());
    for (int y = 0; y < 25; y++) {
        int last = -1;
        for (int x = 0; x < columns; x++) if (screen[(y * columns + x) * 2] != ' ' && screen[(y * columns + x) * 2]) last = x;
        for (int x = 0; x <= last; x++) { u8 c = screen[(y * columns + x) * 2]; putchar(c < 32 || c > 126 ? '#' : c); }
        putchar('\n');
    }
}
int main(int n, char **a) {
    FILE *f = fopen(a[1], "rb");
    u32 size = fread(image, 1, sizeof image, f);
    pc_start(image, size);
    for (int i = atoi(a[2]); i; i--) frame();
    show();
    static const char codes[] = "\0\x1B" "1234567890-=\b\tqwertyuiop[]~\1asdfghjkl;'`\1\\zxcvbnm,./\1*\1 ";
    static const char ups[] = "\0\x1B" "!@#$%^&*()_+\b\0QWERTYUIOP{}\1\1ASDFGHJKL:\"\2\1|ZXCVBNM<>?";
    for (int k = 3; k + 1 < n; k += 2) {
        for (char *c = a[k]; *c; c++) {
            int up = 0, code = 0; char want = *c == '^' ? 27 : *c;
            for (int i = 1; i < 58; i++) if (codes[i] == want) code = i;
            if (!code) for (int i = 1; i < 54; i++) if (ups[i] == want) { code = i; up = 1; }
            if (up) { pc_key(0x2A); frame(); }
            pc_key(code); frame(); frame(); pc_key(code | 0x80); frame();
            if (up) { pc_key(0xAA); frame(); }
        }
        for (int i = atoi(a[k + 1]); i; i--) frame();
        show();
    }
}
