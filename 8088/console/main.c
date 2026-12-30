/* The PC in the Starling-16: screen, keyboard for the pad, and sound.
   This program does not use the library of the console. */
#include "../src/pc.h"
#include "font.h"

#define VDC (*(volatile u16 *)0x800000)
#define VDC_DATA (*(volatile u16 *)0x800002)
#define VDC2 (*(volatile u16 *)0x800010)
#define VDC2_DATA (*(volatile u16 *)0x800012)
#define VPC(n) (*(volatile u8 *)(0x800021 + (n) * 2))
#define VCE(n) (*(volatile u8 *)(0x800041 + (n) * 2))
#define PSG(n) (*(volatile u8 *)(0x800061 + (n) * 2))
#define PAD (*(volatile u16 *)0x800080)

extern const u8 disk[], disk_end[];
volatile u16 fields;

enum { R = 0x10, L = 0x20, X = 0x40, A = 0x80, RIGHT = 0x100, LEFT = 0x200, DOWN = 0x400, UP = 0x800,
       START = 0x1000, SELECT = 0x2000, Y = 0x4000, B = 0x8000 };

static void chip(int n, u16 v) { VDC = n; VDC_DATA = v; }

/* --- Colors ---------------------------------------------------------------
   The chip has 16 rows of colors for the background. Six copies of the letters use
   different colors of a row, so 96 pairs of colors fit on the screen. */
#define PAIRS 96
static u16 pair_of[256];          /* what a cell needs for this color, or 0 */
static u8 pairs;

static const u16 colors[16] = {   /* green, red, blue with 3 bits */
    0000, 0005, 0500, 0505, 0050, 0055, 0250, 0555, 0222, 0227, 0722, 0727, 0272, 0277, 0772, 0777 };

static void color(u16 number, u16 value) {
    VCE(2) = number; VCE(3) = number >> 8; VCE(4) = value; VCE(5) = value >> 8;
}

static u16 pair(u8 look) {
    look &= 0x7F;                 /* no blinking */
    if (pair_of[look]) return pair_of[look];
    int n = pairs;
    if (n == PAIRS) return pair_of[7];
    pairs++;
    int row = n & 15, copy = n >> 4;
    color(row * 16 + copy * 2 + 2, colors[look >> 4]);
    color(row * 16 + copy * 2 + 3, colors[look & 15]);
    return pair_of[look] = row << 12 | (0x100 + copy * 256);
}

/* --- Screen --------------------------------------------------------------- */
static u8 shown_columns, scrolled, cursor_shown;
static int cursor_old = -1;

static void load_font(void) {
    chip(0, 0x1000);
    VDC = 2;
    for (int copy = 1; copy < 7; copy++) {
        u16 low = copy & 1 ? 0xFF00 : 0, high = (copy & 2 ? 0xFF : 0) | (copy & 4 ? 0xFF00 : 0);
        for (const u8 *f = font; f < font + 2048; f += 8) {
            for (int y = 0; y < 8; y++) VDC_DATA = low | f[y];
            for (int y = 0; y < 8; y++) VDC_DATA = high;
        }
    }
}

static void width(void) {
    shown_columns = columns;
    scrolled = 0;
    if (columns == 40) {
        VCE(0) = 1;               /* 7.16 MHz: 320 dots */
        chip(0x0A, 0x0403);
        chip(0x0B, 0x0527);
    } else {
        VCE(0) = 2;               /* 10.74 MHz: 512 dots */
        chip(0x0A, 0x0B02);
        chip(0x0B, 0x043F);
    }
    chip(7, 0);
    dirty = ~0u;
}

static void start_video(void) {
    chip(5, 0);
    VDC2 = 5; VDC2_DATA = 0;
    VPC(0) = 0x11; VPC(1) = 0x11;
    for (int i = 2; i < 6; i++) VPC(i) = 0;
    chip(9, 0x0030);              /* 128 x 32 cells */
    chip(8, 0);
    chip(0x0C, 0x1702);
    chip(0x0D, 0x00DF);
    chip(0x0E, 0x000C);
    chip(0, 0);
    VDC = 2;
    for (int i = 0; i < 4096; i++) VDC_DATA = 0x120;
    load_font();
    color(0, 0);
    pair(7);
    width();
    chip(5, 0x0088);              /* background, and an interrupt after the picture */
}

static void draw_rows(void) {
    u32 rows = dirty;
    dirty = 0;
    const u8 *from = screen;
    for (int y = 0; rows && y < 25; y++, rows >>= 1, from += columns * 2) {
        if (!(rows & 1)) continue;
        VDC = 0; VDC_DATA = y << 7;
        VDC = 2;
        const u16 *f = (const u16 *)from;
        for (int n = columns; n; n--) {
            u16 cell = *f++, base = pair_of[cell & 0x7F];
            if (!base) { base = pair(cell); VDC = 2; }
            VDC_DATA = base + (cell >> 8);
        }
    }
}

static void cell(int column, int row, u8 letter, u8 look) {
    u16 v = pair(look) + letter;
    chip(0, row << 7 | column);
    chip(2, v);
}

static void draw_cursor(void) {
    int now = fields & 16 ? cursor_place() : -1;
    if (now == cursor_old && !cursor_shown) return;
    if (cursor_old >= 0 && now != cursor_old) {
        int x = cursor_old & 255, y = cursor_old >> 8;
        u8 *s = &screen[(y * columns + x) * 2];
        cell(x, y, s[0], s[1]);
    }
    if (now >= 0) {
        int x = now & 255, y = now >> 8;
        u8 *s = &screen[(y * columns + x) * 2];
        cell(x, y, s[0], s[1] == 7 || s[1] == 0 ? 0x70 : (s[1] >> 4 | s[1] << 4) & 0x7F);
    }
    cursor_old = now;
}

/* --- Keyboard for the pad ------------------------------------------------- */
struct key { u8 row, column, wide, scan; char name[4]; };
static const struct key keys[] = {
    {0,0,1,2,"1"},{0,2,1,3,"2"},{0,4,1,4,"3"},{0,6,1,5,"4"},{0,8,1,6,"5"},{0,10,1,7,"6"},{0,12,1,8,"7"},
    {0,14,1,9,"8"},{0,16,1,10,"9"},{0,18,1,11,"0"},{0,20,1,12,"-"},{0,22,1,13,"="},{0,24,1,0x2B,"\\"},{0,26,1,0x29,"`"},
    {0,29,3,1,"Esc"},{0,33,2,0xF0,"Fn"},{0,36,3,0x53,"Del"},
    {1,0,1,16,"q"},{1,2,1,17,"w"},{1,4,1,18,"e"},{1,6,1,19,"r"},{1,8,1,20,"t"},{1,10,1,21,"y"},{1,12,1,22,"u"},
    {1,14,1,23,"i"},{1,16,1,24,"o"},{1,18,1,25,"p"},{1,20,1,26,"["},{1,22,1,27,"]"},{1,24,1,0x28,"'"},
    {1,29,3,15,"Tab"},{1,33,2,0x1D,"Ct"},{1,36,3,0x38,"Alt"},
    {2,0,1,30,"a"},{2,2,1,31,"s"},{2,4,1,32,"d"},{2,6,1,33,"f"},{2,8,1,34,"g"},{2,10,1,35,"h"},{2,12,1,36,"j"},
    {2,14,1,37,"k"},{2,16,1,38,"l"},{2,18,1,0x27,";"},{2,20,1,44,"z"},{2,22,1,45,"x"},{2,24,1,46,"c"},{2,26,1,47,"v"},
    {2,28,1,48,"b"},{2,30,1,49,"n"},{2,32,1,50,"m"},{2,34,1,51,","},{2,36,1,52,"."},{2,38,1,53,"/"} };
#define KEYS (sizeof keys / sizeof keys[0])
static const char uppers[] = "1!2@3#4$5%6^7&8*9(0)-_=+\\|`~[{]}'\";:,<.>/?";
static u8 chosen, held_ctrl, held_alt, fn, is_shift, board_dirty = 1, is_pad;
static u16 old_pad, repeat;

static void draw_board(void) {
    int left = scrolled ? 16 : 0;
    board_dirty = 0;
    for (int y = 0; y < 3; y++) {
        chip(0, (25 + y) << 7);
        VDC = 2;
        u16 v = pair(0x17) + ' ';
        VDC = 2;
        for (int i = 0; i < 128; i++) VDC_DATA = v;
    }
    if (is_pad) {
        static const char text[] = "Arrows  A: space  B: Esc  X: Enter Y: Y  L: N  R: Ctrl  SELECT: back";
        int x = 0, y = 26;
        for (const char *t = text; *t; t++) {
            cell(left + x + 1, y, *t, 0x1E);
            if (++x == 35) { x = 0; y++; }
        }
        return;
    }
    for (unsigned i = 0; i < KEYS; i++) {
        const struct key *k = &keys[i];
        u8 look = i == chosen ? 0x70 : 0x17;
        if ((k->scan == 0x1D && held_ctrl) || (k->scan == 0x38 && held_alt) || (k->scan == 0xF0 && fn))
            look = i == chosen ? 0x74 : 0x1E;
        for (int n = 0; n < k->wide; n++) {
            char c = k->name[n];
            if (is_shift && k->wide == 1) {
                if (c >= 'a' && c <= 'z') c -= 32;
                else for (const char *u = uppers; *u; u += 2) if (*u == c) { c = u[1]; break; }
            }
            cell(left + k->column + n, 25 + k->row, c, look);
        }
    }
}

static void type(u8 scan) { pc_key(scan); pc_key(scan | 0x80); }

static void move(int down, int right) {
    const struct key *k = &keys[chosen];
    int best = -1, score = 1000;
    for (unsigned i = 0; i < KEYS; i++) {
        const struct key *n = &keys[i];
        int far;
        if (down) {
            if (n->row != (down > 0 ? (k->row == 2 ? 0 : k->row + 1) : (k->row == 0 ? 2 : k->row - 1))) continue;
            far = n->column - k->column;
            if (far < 0) far = -far;
        } else {
            if (n->row != k->row || i == chosen) continue;
            far = (n->column - k->column) * right;
            if (far < 0) far += 64;
        }
        if (far < score) { score = far; best = i; }
    }
    if (best >= 0) chosen = best;
    board_dirty = 1;
}

static void press(void) {
    u8 scan = keys[chosen].scan;
    board_dirty = 1;
    if (scan == 0x1D) { held_ctrl ^= 1; return; }
    if (scan == 0x38) { held_alt ^= 1; return; }
    if (scan == 0xF0) { fn ^= 1; return; }
    if (fn && scan >= 2 && scan <= 11) { scan += 0x39; fn = 0; }
    if (is_shift) pc_key(0x2A);
    if (held_ctrl) pc_key(0x1D);
    if (held_alt) pc_key(0x38);
    type(scan);
    if (held_alt) pc_key(0xB8);
    if (held_ctrl) pc_key(0x9D);
    if (is_shift) pc_key(0xAA);
    held_ctrl = held_alt = 0;
}

static void pad(void) {
    u16 now = PAD, down = now & ~old_pad, changed = now ^ old_pad;
    static const struct { u16 button; u8 scan; } arrows[] = {
        {UP, 0x48}, {DOWN, 0x50}, {LEFT, 0x4B}, {RIGHT, 0x4D}, {A, 0x39}, {B, 1}, {X, 0x1C}, {Y, 0x15}, {L, 0x31}, {R, 0x1D}, {START, 0x1C} };
    old_pad = now;
    if (down & SELECT) {
        /* Let go of all keys */
        if (is_pad) for (unsigned i = 0; i < 11; i++) if (now & arrows[i].button) pc_key(arrows[i].scan | 0x80);
        is_pad ^= 1;
        board_dirty = 1;
        return;
    }
    /* A button that stays down does it again. */
    u16 again = now & (UP | DOWN | LEFT | RIGHT | A | B | X);
    if (again && !(changed & again)) {
        if (++repeat == 24) { down |= again; repeat = 20; }
    } else repeat = 0;
    if (is_pad) {
        for (unsigned i = 0; i < 11; i++) {
            if (down & arrows[i].button) pc_key(arrows[i].scan);
            else if (changed & ~now & arrows[i].button) pc_key(arrows[i].scan | 0x80);
        }
        return;
    }
    if (((now & Y) != 0) != is_shift) { is_shift ^= 1; board_dirty = 1; }
    if (now & L) {
        for (unsigned i = 0; i < 4; i++) if (down & arrows[i].button) type(arrows[i].scan);
    } else {
        if (down & UP) move(-1, 0);
        if (down & DOWN) move(1, 0);
        if (down & LEFT) move(0, -1);
        if (down & RIGHT) move(0, 1);
    }
    if (down & A) press();
    if (down & B) type(0x0E);
    if (down & X) type(0x39);
    if (down & START) type(0x1C);
    if (down & R) { held_ctrl ^= 1; board_dirty = 1; }
}

/* --- Sound ---------------------------------------------------------------- */
static u16 beep_old;
static void start_sound(void) {
    PSG(0) = 0; PSG(1) = 0xFF; PSG(4) = 0; PSG(5) = 0xFF;
    for (int i = 0; i < 32; i++) PSG(6) = i < 16 ? 31 : 0;
}
static void sound(void) {
    if (beep == beep_old) return;
    beep_old = beep;
    u16 period = beep ? ((beep >> 2) * 3) >> 3 : 0;
    if (period > 0xFFF) period = 0xFFF;
    PSG(0) = 0;
    PSG(2) = period; PSG(3) = period >> 8;
    PSG(4) = beep ? 0x9B : 0;
}

#ifdef SELFTEST
#include "../tests/translator.c"
#endif

void main(void) {
    u16 done = 0;
    start_video();
#ifdef SELFTEST
    selftest();
#endif
    start_sound();
    pc_start(disk, disk_end - disk);
    __asm__ volatile("move.w #0x2000, %%sr" ::: "cc");
    for (;;) {
        pc_run();
        if (!cpu.stop) __asm__ volatile("stop #0x2000" ::: "cc");
        if (!cpu.stop) continue;
        cpu.stop = 0;
        if (columns != shown_columns) { width(); board_dirty = 1; }
        int cursor = cursor_place();
        if (columns == 80 && cursor >= 0) {
            u8 x = cursor & 255, want = scrolled ? x >= 14 : x >= 62;
            if (want != scrolled) { scrolled = want; chip(7, want ? 128 : 0); board_dirty = 1; }
        }
        if (dirty) { draw_rows(); cursor_old = -1; }
        draw_cursor();
        pad();
        if (board_dirty) draw_board();
        sound();
        for (int n = 0; done != fields && n < 8; n++) { done++; pc_frame(); }
        done = fields;
    }
}
