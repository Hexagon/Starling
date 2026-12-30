/* The PC: memory above the RAM, ports, and the BIOS */
#include "pc.h"
#include "bios.h"

u8 screen[4096] __attribute__((aligned(4)));
u32 dirty;
u8 columns = 40;
u8 idle;
u16 beep;

static const u8 *disk;
static u32 disk_sectors;
static u8 sides, per_track;
static u8 disk_status;

/* Sectors that were written stay here until the console is turned off. */
#define KEPT 16
static u8 kept[KEPT][512];
static u16 kept_number[KEPT];
static u8 kept_count;

static u8 keys[16], key_in, key_out, key_now;
static u8 ticks_due;
static u16 tick_part;
static u8 crtc_index, port61, timer_low, timer_state;
static u16 timer_reload[3], timer_latch;
static u8 timer_latched, status_3da, irq_mask, timer_mode;

/* --- Data of the BIOS, at 0040:0000 --- */
#define DATA(n) memory[0x400 + (n)]
static u16 data16(int n) { return DATA(n) | DATA(n + 1) << 8; }
static void set16(int n, u16 v) { DATA(n) = v; DATA(n + 1) = v >> 8; }
enum { EQUIPMENT = 0x10, KILOBYTES = 0x13, SHIFTS = 0x17, HEAD = 0x1A, TAIL = 0x1C, KEYBUF = 0x1E,
       MODE = 0x49, COLUMNS = 0x4A, PAGE_SIZE = 0x4C, CURSOR = 0x50, SHAPE = 0x60, PAGE = 0x62,
       CRTC = 0x63, TICKS = 0x6C, OVERFLOW = 0x70, KEYBUF_START = 0x80, KEYBUF_END = 0x82 };

/* --- Memory above the RAM --- */
u8 far_read(u32 a) {
    if ((a & 0xF8000) == 0xB8000) return screen[a & 0xFFF];
    if (a >= 0xFE000) return bios_rom[a - 0xFE000];
    return 0xFF;
}

static void changed(u16 at) {
    int row = 0;
    u16 line = columns * 2;
    while (at >= line) { at -= line; row++; }
    if (row < 25) dirty |= 1u << row;
}
void far_write(u32 a, u8 v) {
    if ((a & 0xF8000) == 0xB8000) {
        a &= 0xFFF;
        if (screen[a] == v) return;
        screen[a] = v;
        changed(a);
    }
}

/* --- Ports --- */
u8 port_in(u16 port) {
    switch (port) {
    case 0x21: return irq_mask;
    case 0x40:
        /* Nobody measures exactly here, but the count has to go down. */
        if (!timer_latched) timer_latch -= 1237;
        timer_low ^= 1;
        if (timer_low) return timer_latch;
        timer_latched = 0;
        return timer_latch >> 8;
    case 0x60: return key_now;
    case 0x61: return port61 ^= 0x10;
    case 0x62: return 0;
    case 0x3D5:
        if (crtc_index == 14 || crtc_index == 15) {
            u16 c = DATA(CURSOR) + DATA(CURSOR + 1) * columns;
            return crtc_index == 14 ? c >> 8 : c;
        }
        return 0;
    case 0x3DA: status_3da = (status_3da + 1) & 7; return "\0\1\0\1\0\1\x09\x09"[status_3da];
    case 0x201: return 0xF0;
    }
    return 0xFF;
}

static void speaker(void) { beep = (port61 & 3) == 3 ? timer_reload[2] : 0; }
void port_out(u16 port, u8 v) {
    switch (port) {
    case 0x21: irq_mask = v; break;
    case 0x40: case 0x42: {
        u16 *r = &timer_reload[port & 3];
        if (timer_state ^= 1) *r = (*r & 0xFF00) | v;
        else { *r = (*r & 0xFF) | v << 8; speaker(); }
        break;
    }
    case 0x43:
        timer_mode = v;
        timer_state = timer_low = 0;
        if ((v & 0x30) == 0) { timer_latched = 1; timer_latch -= 577; }
        break;
    case 0x61: port61 = v; speaker(); break;
    case 0x3D4: crtc_index = v; break;
    case 0x3D5:
        if (crtc_index == 14 || crtc_index == 15) {
            u16 c = DATA(CURSOR) + DATA(CURSOR + 1) * columns;
            c = crtc_index == 14 ? (c & 0xFF) | v << 8 : (c & 0xFF00) | v;
            u8 row = 0;
            while (c >= columns && row < 25) { c -= columns; row++; }
            DATA(CURSOR) = c;
            DATA(CURSOR + 1) = row;
        }
        break;
    }
}

/* --- Registers in the BIOS --- */
#define AL_ (cpu.r[AX] & 0xFF)
#define AH_ (cpu.r[AX] >> 8)
#define BL_ (cpu.r[BX] & 0xFF)
#define BH_ (cpu.r[BX] >> 8)
#define CL_ (cpu.r[CX] & 0xFF)
#define CH_ (cpu.r[CX] >> 8)
#define DL_ (cpu.r[DX] & 0xFF)
#define DH_ (cpu.r[DX] >> 8)
static void set_al(u8 v) { cpu.r[AX] = (cpu.r[AX] & 0xFF00) | v; }
static void set_ah(u8 v) { cpu.r[AX] = (cpu.r[AX] & 0xFF) | v << 8; }

/* Flags for the program: IRET takes them from the stack. */
static void answer(u8 mask, int yes) {
    u32 a = cpu.base[SS] + (u16)(cpu.r[SP] + 4);
    if (a >= MEM_SIZE) return;
    memory[a] = yes ? memory[a] | mask : memory[a] & ~mask;
}

/* --- Screen --- */
static u16 place(int column, int row) { return ((u16)row * (u16)columns + column) * 2; }

static void set_mode(u8 mode) {
    /* Pictures with dots are not there: a text mode instead */
    u8 m = mode & 0x7F;
    if (m > 3) m = 3;
    DATA(MODE) = m;
    columns = m < 2 ? 40 : 80;
    set16(COLUMNS, columns);
    set16(PAGE_SIZE, columns * 2 * 25 > 2048 ? 4096 : 2048);
    for (int i = 0; i < 16; i++) DATA(CURSOR + i) = 0;
    set16(SHAPE, 0x0607);
    DATA(PAGE) = 0;
    set16(CRTC, 0x3D4);
    if (!(mode & 0x80)) for (int i = 0; i < 4096; i += 2) { screen[i] = ' '; screen[i + 1] = 7; }
    dirty = ~0u;
}

static void scroll(int up, int lines, u8 color, int left, int top, int right, int bottom) {
    if (right >= columns) right = columns - 1;
    if (bottom > 24) bottom = 24;
    if (left > right || top > bottom) return;
    int height = bottom - top + 1, wide = right - left + 1;
    if (lines == 0 || lines > height) lines = height;
    for (int i = 0; i < height; i++) {
        int to = up ? top + i : bottom - i, from = up ? to + lines : to - lines;
        u16 *t = (u16 *)&screen[place(left, to)];
        if (i < height - lines) {
            const u16 *f = (const u16 *)&screen[place(left, from)];
            for (int n = wide; n; n--) *t++ = *f++;
        } else {
            u8 *b = (u8 *)t;
            for (int n = wide; n; n--) { *b++ = ' '; *b++ = color; }
        }
        dirty |= 1u << to;
    }
}

static void put(int column, int row, u8 letter) {
    if (row > 24 || column >= columns) return;
    screen[place(column, row)] = letter;
    dirty |= 1u << row;
}

static void teletype(u8 c) {
    int x = DATA(CURSOR), y = DATA(CURSOR + 1);
    switch (c) {
    case 7: port61 |= 3; timer_reload[2] = 1356; beep = 1356; ticks_due |= 0x80; return;
    case 8: if (x) x--; break;
    case 13: x = 0; break;
    case 10: y++; break;
    default:
        put(x, y, c);
        if (++x == columns) { x = 0; y++; }
    }
    if (y > 24) {
        scroll(1, 1, screen[place(0, 24) + 1], 0, 0, columns - 1, 24);
        y = 24;
    }
    DATA(CURSOR) = x;
    DATA(CURSOR + 1) = y;
}

/* The console of DOS, which knows some ANSI codes */
static u8 ansi_state, ansi_count, ansi_color = 7;
static u8 ansi_number[4];
static void console(u8 c) {
    if (ansi_state == 0) {
        if (c == 27) { ansi_state = 1; return; }
        if (c >= ' ' && ansi_color != 7) screen[place(DATA(CURSOR), DATA(CURSOR + 1)) + 1] = ansi_color;
        teletype(c);
        return;
    }
    if (ansi_state == 1) {
        ansi_state = c == '[' ? 2 : 0;
        ansi_count = 0;
        for (int i = 0; i < 4; i++) ansi_number[i] = 0;
        return;
    }
    if (c >= '0' && c <= '9') { ansi_number[ansi_count] = ansi_number[ansi_count] * 10 + c - '0'; return; }
    if (c == ';') { ansi_count = (ansi_count + 1) & 3; return; }
    ansi_state = 0;
    int x = DATA(CURSOR), y = DATA(CURSOR + 1), n = ansi_number[0] ? ansi_number[0] : 1;
    switch (c) {
    case 'A': y -= n; break;
    case 'B': y += n; break;
    case 'C': x += n; break;
    case 'D': x -= n; break;
    case 'H': case 'f': y = n - 1; x = ansi_number[1] ? ansi_number[1] - 1 : 0; break;
    case 'J': scroll(1, 0, ansi_color, 0, 0, columns - 1, 24); x = y = 0; break;
    case 'K': scroll(1, 0, ansi_color, x, y, columns - 1, y); break;
    case 'm':
        for (int i = 0; i <= ansi_count; i++) {
            static const u8 of[8] = {0, 4, 2, 6, 1, 5, 3, 7};
            u8 v = ansi_number[i];
            if (v == 0) ansi_color = 7;
            else if (v == 1) ansi_color |= 8;
            else if (v == 7) ansi_color = 0x70;
            else if (v >= 30 && v < 38) ansi_color = (ansi_color & 0xF8) | of[v - 30];
            else if (v >= 40 && v < 48) ansi_color = (ansi_color & 0x0F) | of[v - 40] << 4;
        }
    }
    DATA(CURSOR) = x < 0 ? 0 : x >= columns ? columns - 1 : x;
    DATA(CURSOR + 1) = y < 0 ? 0 : y > 24 ? 24 : y;
}

int cursor_place(void) {
    if (DATA(SHAPE + 1) & 0x20) return -1;
    return DATA(CURSOR) | DATA(CURSOR + 1) << 8;
}

static void video(void) {
    int x = DATA(CURSOR), y = DATA(CURSOR + 1);
    switch (AH_) {
    case 0x00: set_mode(AL_); break;
    case 0x01: DATA(SHAPE) = CL_; DATA(SHAPE + 1) = CH_; break;
    case 0x02: DATA(CURSOR) = DL_; DATA(CURSOR + 1) = DH_ > 24 ? 24 : DH_; break;
    case 0x03: cpu.r[DX] = x | y << 8; cpu.r[CX] = data16(SHAPE); break;
    case 0x06: scroll(1, AL_, BH_, CL_, CH_, DL_, DH_); break;
    case 0x07: scroll(0, AL_, BH_, CL_, CH_, DL_, DH_); break;
    case 0x08: cpu.r[AX] = screen[place(x, y)] | screen[place(x, y) + 1] << 8; break;
    case 0x09: case 0x0A:
        for (u16 n = cpu.r[CX]; n && y < 25; n--) {
            put(x, y, AL_);
            if (AH_ == 9) screen[place(x, y) + 1] = BL_;
            if (++x == columns) { x = 0; y++; }
        }
        break;
    case 0x0E: teletype(AL_); break;
    case 0xF0: console(AL_); break;       /* for IO.SYS */
    case 0x0F: cpu.r[AX] = DATA(MODE) | columns << 8; cpu.r[BX] &= 0xFF; break;
    case 0x13: {
        u32 from = cpu.base[ES] + cpu.r[BP];
        u8 old_x = x, old_y = y;
        DATA(CURSOR) = DL_;
        DATA(CURSOR + 1) = DH_;
        for (u16 n = cpu.r[CX]; n; n--) {
            u8 c = from < MEM_SIZE ? memory[from] : far_read(from), color = BL_;
            from++;
            if (AL_ & 2) { color = from < MEM_SIZE ? memory[from] : far_read(from); from++; }
            if (c > 13 || c < 7) screen[place(DATA(CURSOR), DATA(CURSOR + 1)) + 1] = color;
            teletype(c);
        }
        if (!(AL_ & 1)) { DATA(CURSOR) = old_x; DATA(CURSOR + 1) = old_y; }
    }
    }
}

/* --- Disk --- */
static void copy(u8 *to, const u8 *from, int n) { while (n--) *to++ = *from++; }

static u8 *find_kept(u16 number, int add) {
    for (int i = 0; i < kept_count; i++) if (kept_number[i] == number) return kept[i];
    if (!add || kept_count == KEPT) return 0;
    kept_number[kept_count] = number;
    return kept[kept_count++];
}

static u8 sectors(int count, int write) {
    int track = CH_, sector = CL_ & 63, side = DH_;
    u32 a = cpu.base[ES] + cpu.r[BX];
    if (sector == 0 || sector > per_track || side >= sides) return 4;
    u32 number = track;
    number = (u16)number * (u16)(sides * per_track) + (u16)(side * per_track) + sector - 1;
    set_al(0);
    if (!write) code_changed(a, (u32)count << 9);
    for (int n = 0; n < count; n++, number++, a += 512) {
        if (number >= disk_sectors) return 4;
        if (a + 512 > MEM_SIZE) return 9;
        if (write) {
            u8 *to = find_kept(number, 1);
            if (!to) return 3;
            copy(to, memory + a, 512);
        } else {
            const u8 *from = find_kept(number, 0);
            copy(memory + a, from ? from : disk + (number << 9), 512);
        }
        set_al(n + 1);
    }
    return 0;
}

static void disks(void) {
    u8 error = 0, op = AH_;
    if (op != 0 && op != 1 && DL_ != 0) error = op == 8 || op == 0x15 ? 1 : 0x80;
    else switch (op) {
    case 0: break;
    case 1: error = disk_status; break;
    case 2: error = sectors(AL_, 0); break;
    case 3: error = sectors(AL_, 1); break;
    case 4: break;
    case 8:
        cpu.r[CX] = 39 << 8 | per_track;
        cpu.r[DX] = 0x0101;
        cpu.r[BX] = 1;
        break;
    case 0x15: cpu.r[AX] = 0x0100; answer(CF, 0); return;
    case 0x16: break;
    default: error = 1;
    }
    disk_status = error;
    set_ah(error);
    answer(CF, error != 0);
}

/* --- Keyboard --- */
static const char plain[] = "\0\x1B" "1234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ";
static const char upper[] = "\0\x1B" "!@#$%^&*()_+\b\0QWERTYUIOP{}\r\0ASDFGHJKL:\"~\0|ZXCVBNM<>?\0*\0 ";

static void typed(void) {
    u8 scan = key_now, code = scan & 0x7F, shifts = DATA(SHIFTS), bit = 0;
    if (code == 0x2A) bit = 2;
    if (code == 0x36) bit = 1;
    if (code == 0x1D) bit = 4;
    if (code == 0x38) bit = 8;
    if (bit) { DATA(SHIFTS) = scan & 0x80 ? shifts & ~bit : shifts | bit; return; }
    if (scan & 0x80) return;
    if (code == 0x3A) { DATA(SHIFTS) ^= 0x40; return; }
    u8 letter = 0;
    if (code <= 0x39) {
        letter = shifts & 3 ? upper[code] : plain[code];
        if (shifts & 0x40 && ((letter | 32) >= 'a' && (letter | 32) <= 'z')) letter ^= 32;
        if (shifts & 4) letter = (letter | 32) >= 'a' && (letter | 32) <= 'z' ? letter & 31 : code == 0x1C ? 10 : code == 0x39 ? ' ' : 0;
        if (shifts & 8) letter = 0;
    } else if (code >= 0x3B && code <= 0x44) {
        if (shifts & 8) code += 0x2D; else if (shifts & 4) code += 0x23; else if (shifts & 3) code += 0x19;
    } else if (code < 0x47 || code > 0x53) return;
    if (code <= 0x39 && letter == 0 && !(shifts & 12)) return;
    u16 tail = data16(TAIL), next = tail + 2;
    if (next == data16(KEYBUF_END)) next = data16(KEYBUF_START);
    if (next == data16(HEAD)) return;
    DATA(tail) = letter;
    DATA(tail + 1) = code;
    set16(TAIL, next);
}

static void keyboard(void) {
    u16 head = data16(HEAD);
    int is_empty = head == data16(TAIL);
    switch (AH_ & 0xEF) {
    case 0:
        if (is_empty) { cpu.ip -= 2; idle = 1; return; }
        cpu.r[AX] = data16(head);
        head += 2;
        set16(HEAD, head == data16(KEYBUF_END) ? data16(KEYBUF_START) : head);
        break;
    case 1:
        answer(ZF, is_empty);
        if (!is_empty) cpu.r[AX] = data16(head);
        break;
    case 2: set_al(DATA(SHIFTS)); break;
    }
}

void pc_key(u8 scan) {
    u8 next = (key_in + 1) & 15;
    if (next == key_out) return;
    keys[key_in] = scan;
    key_in = next;
}

/* --- The BIOS --- */
static void boot(void) {
    copy(memory + 0x7C00, disk, 512);
    code_changed(0x7C00, 512);
    cpu.r[DX] = 0;
    cpu_segment(CS, 0);
    cpu_segment(SS, 0);
    cpu_segment(DS, 0);
    cpu_segment(ES, 0);
    cpu.r[SP] = 0x7C00;
    cpu.ip = 0x7C00;
    cpu.other |= IF;
}

static void message(const char *text) { while (*text) teletype(*text++); }

void bios(int n) {
    switch (n) {
    case 0x00: message("\r\nDivide error\r\n"); break;
    case 0x08:
        if (++DATA(TICKS) == 0 && ++DATA(TICKS + 1) == 0) ++DATA(TICKS + 2);
        if (data16(TICKS + 2) == 0x18 && data16(TICKS) == 0xB0) {
            set16(TICKS, 0); set16(TICKS + 2, 0); DATA(OVERFLOW) = 1;
        }
        break;
    case 0x09: typed(); break;
    case 0x10: video(); break;
    case 0x11: cpu.r[AX] = data16(EQUIPMENT); break;
    case 0x12: cpu.r[AX] = data16(KILOBYTES); break;
    case 0x13: disks(); break;
    case 0x14: set_ah(0x80); break;
    case 0x15: set_ah(0x86); answer(CF, 1); break;
    case 0x16: keyboard(); break;
    case 0x17: set_ah(0x01); break;
    case 0x18: message("No BASIC in this ROM\r\n"); cpu.halted = 1; break;
    case 0x19: boot(); break;
    case 0x1A:
        if (AH_ == 0) {
            cpu.r[CX] = data16(TICKS + 2);
            cpu.r[DX] = data16(TICKS);
            set_al(DATA(OVERFLOW));
            DATA(OVERFLOW) = 0;
        } else if (AH_ == 1) {
            set16(TICKS + 2, cpu.r[CX]);
            set16(TICKS, cpu.r[DX]);
            DATA(OVERFLOW) = 0;
        } else answer(CF, 1);
        break;
    }
}

void pc_start(const u8 *image, u32 size) {
    disk = image;
    disk_sectors = size >> 9;
    per_track = image[0x18] ? image[0x18] : 9;
    sides = image[0x1A] ? image[0x1A] : 2;
    cpu_reset(memory);
    for (int i = 0; i < 0x20; i++) {
        u16 v = bios_rom[BIOS_VECTORS + i * 2] | bios_rom[BIOS_VECTORS + i * 2 + 1] << 8;
        memory[i * 4] = v;
        memory[i * 4 + 1] = v >> 8;
        memory[i * 4 + 3] = v ? 0xF0 : 0;
    }
    set16(EQUIPMENT, 0x0021);
    set16(KILOBYTES, MEM_SIZE >> 10);
    set16(HEAD, KEYBUF);
    set16(TAIL, KEYBUF);
    set16(KEYBUF_START, KEYBUF);
    set16(KEYBUF_END, KEYBUF + 32);
    set_mode(1);
    boot();
}

/* 18.2 timer interrupts a second out of 60 frames */
void pc_frame(void) {
    u32 sum = tick_part + 19886u;
    tick_part = sum;
    if (sum >> 16 && (ticks_due & 0x7F) < 4) ticks_due++;
    if (ticks_due & 0x80 && sum >> 16) { ticks_due &= 0x7F; port61 &= ~3; beep = 0; }
}

/* Interrupts that wait, and then some instructions. 0 if there is nothing to do. */
int pc_slice(void) {
    if (cpu.other & IF) {
        if (ticks_due & 0x7F && !(irq_mask & 1)) { ticks_due--; idle = 0; cpu_interrupt(8); }
        else if (key_in != key_out && !(irq_mask & 2)) {
            key_now = keys[key_out];
            key_out = (key_out + 1) & 15;
            idle = 0;
            cpu_interrupt(9);
        } else if (idle || cpu.halted) return 0;
    } else if (cpu.halted) return 0;
#ifdef TRANSLATE
    translate_run((ticks_due & 0x7F) || key_in != key_out);
#else
    cpu_run(64);
#endif
    return 1;
}

void pc_run(void) { while (!cpu.stop && pc_slice()) {} }
