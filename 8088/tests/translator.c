/* Runs random programs twice in the console, translated and by the interpreter, and
   compares registers, flags and memory: `make build/test.rom` */
extern int wrapped;
extern u8 often;
extern u32 translated, flushes;
void translate_run(int is_short);

static u32 seed = 0x12345678;
static u16 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed >> 8; }

static void put_text(int row, int column, const char *t) {
    for (; *t; t++, column++) { screen[(row * 40 + column) * 2] = *t; }
    dirty = ~0u;
}
static void put_hex(int row, int column, u32 v, int digits) {
    while (digits--) { screen[(row * 40 + column + digits) * 2] = "0123456789ABCDEF"[v & 15]; v >>= 4; }
    dirty = ~0u;
}

static const u8 ops[] = {
    0x00,0x01,0x02,0x03,0x04,0x05,0x08,0x09,0x0A,0x0B,0x10,0x11,0x12,0x13,0x14,0x15,0x18,0x19,0x1A,0x1B,0x1C,0x1D,
    0x20,0x23,0x28,0x29,0x2A,0x2B,0x2C,0x2D,0x30,0x31,0x32,0x33,0x34,0x38,0x39,0x3A,0x3B,0x3C,0x3D,
    0x40,0x41,0x43,0x45,0x46,0x48,0x49,0x4B,0x4D,0x4F,0x50,0x51,0x53,0x54,0x55,0x56,0x58,0x59,0x5A,0x5B,0x5D,0x5F,
    0x80,0x81,0x83,0x80,0x81,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8A,0x8B,0x88,0x89,0x8A,0x8B,0x8D,0x8C,
    0x91,0x95,0x97,0x98,0x99,0xA0,0xA1,0xA2,0xA3,0xA4,0xA5,0xA8,0xA9,0xAA,0xAB,0xAC,0xAD,0xA6,0xAF,
    0xB0,0xB4,0xB7,0xB8,0xBB,0xBD,0xBE,0xC6,0xC7,0xD0,0xD1,0xD0,0xD1,0xD2,0xD3,0xD7,0xF5,0xF6,0xF7,0xF8,0xF9,0xFE,0xFF,
    0x72,0x73,0x74,0x75,0x76,0x77,0x78,0x7C,0x7D,0x7E,0x7F,0x70,0xE3,0xE2,0xEB,0xE8,0x06,0x1E,0x07,0x1F,0x8E,0x8E,0xC4,0xC5,0xFC,0x26,0x2E,0x36,0x9F,0x9E,0x27,0xF3 };

/* A program at `at`, and its end */
static u8 *program(u8 *at) {
    int count = 1 + (rnd() & 15);
    while (count--) {
        u8 n;
        do n = rnd(); while (n >= sizeof ops);
        u8 op = ops[n];
        if (op == 0x26 || op == 0x2E || op == 0x36) { *at++ = op; op = 0x8A + (rnd() & 1); }
        if (op == 0xF3) { *at++ = op; op = 0xA4 + (rnd() & 1); }
        u8 has_m = (op < 0x40 && (op & 7) < 4) || (op >= 0x80 && op < 0x8F) || op == 0xC4 || op == 0xC5 || op == 0xC6 || op == 0xC7 || (op >= 0xD0 && op < 0xD4) || op == 0xF6 || op == 0xF7 || op >= 0xFE;
        u8 m = rnd(), reg = m >> 3 & 7;
        *at++ = op;
        if (has_m) {
            if (op == 0x8D && m >= 0xC0) m &= 0x7F;
            if (op == 0x8C) m &= 0xDF;
            if (op == 0x8E) m = (m & 0xC7) | (rnd() & 1 ? 0x18 : 0);
            if ((op == 0xC4 || op == 0xC5) && m >= 0xC0) m &= 0x7F;
            if (op == 0xC6 || op == 0xC7) m &= 0xC7;
            if (op == 0xF6 || op == 0xF7) { if (reg == 1 || reg > 5) m &= 0xC7; }
            if (op == 0xFE) m &= 0xCF;
            if (op == 0xFF) { m &= 0xCF; if (rnd() & 1) m |= 0x30; }
            if (op >= 0xD0 && op < 0xD4 && reg == 6) m &= 0xC7;
            reg = m >> 3 & 7;
            *at++ = m;
            if ((m & 0xC7) == 6 || (m >= 0x80 && m < 0xC0)) { *at++ = rnd(); *at++ = rnd(); }
            else if (m >= 0x40 && m < 0x80) *at++ = rnd();
        }
        int imm = 0;
        if (op < 0x40 && (op & 7) == 4) imm = 1;
        if (op < 0x40 && (op & 7) == 5) imm = 2;
        if (op == 0x80 || op == 0x83 || op == 0xA8 || op == 0xC6 || (op & 0xF8) == 0xB0 || (op == 0xF6 && reg < 2)) imm = 1;
        if (op == 0x81 || op == 0xA9 || op == 0xC7 || (op & 0xF8) == 0xB8 || (op == 0xF7 && reg < 2) || (op >= 0xA0 && op < 0xA4)) imm = 2;
        /* Jumps go a little forward: over what comes, into the middle too, but not past the end */
        if ((op & 0xF0) == 0x70 || op == 0xE3 || op == 0xE2 || op == 0xEB) { *at++ = 0; continue; }
        if (op == 0xE8) { *at++ = 0; *at++ = 0; continue; }
        while (imm--) *at++ = rnd() & 1 ? rnd() : (rnd() & 7);
    }
    return at;
}

#define BANK 0x10000u
static void copy_bank(u8 *to, const u8 *from) {
    u32 *t = (u32 *)to; const u32 *f = (const u32 *)from;
    for (int n = 0x800; n; n--) { *t++ = *f++; *t++ = *f++; *t++ = *f++; *t++ = *f++; *t++ = *f++; *t++ = *f++; *t++ = *f++; *t++ = *f++; }
}
static const u32 *differs(const u8 *a, const u8 *b) {
    const u32 *x = (const u32 *)a, *y = (const u32 *)b;
    for (int n = 0x4000; n; n--) if (*x++ != *y++) return x - 1;
    return 0;
}

static u16 start_r[8], start_s[4], start_flags, result[2][14];
static void prepare(void) {
    for (int i = 0; i < 8; i++) cpu.r[i] = start_r[i];
    for (int i = 0; i < 4; i++) cpu_segment(i, start_s[i]);
    cpu.ip = 0x4000;
    cpu.halted = 0;
    cpu_set_flags(start_flags);
}
static void finish(int n) {
    for (int i = 0; i < 8; i++) result[n][i] = cpu.r[i];
    for (int i = 0; i < 4; i++) result[n][8 + i] = cpu.s[i];
    result[n][12] = cpu.ip;
    result[n][13] = cpu_flags() & (CF | ZF | SF | OF);
}

/* Run what bank 1 has both ways. 0: the same, 1: different, 2: not a fair test */
static const u32 *bad;
static u16 path[41];
static int both(int is_first) {
    copy_bank(memory, memory + BANK);
    code_changed(0, BANK);
    prepare();
    wrapped = 0;
    int n = 0;
    for (; n < 40 && !cpu.halted; n++) { if (is_first) path[n] = cpu.ip; cpu_run(1); }
    if (is_first) path[n] = 0;
    if (!cpu.halted || wrapped) return 2;
    finish(0);
    copy_bank(memory + 2 * BANK, memory);
    copy_bank(memory, memory + BANK);
    code_changed(0, BANK);
    prepare();
    for (n = 0; n < 60 && !cpu.halted; n++) { cpu.stop = 0; translate_run(1); }
    finish(1);
    bad = differs(memory, memory + 2 * BANK);
    if (bad) return 1;
    for (int i = 0; i < 14; i++) if (result[0][i] != result[1][i]) return 1;
    return 0;
}

static void selftest(void) {
    pc_start(disk, 720 * 512);
    columns = 40;
    often = 1;
    u32 *w = (u32 *)memory;
    for (int i = 0; i < 0x8000; i++) *w++ = (u32)rnd() << 16 | rnd();
    u32 good = 0;
    for (;;) {
        /* Bank 1 is what the memory was, and bank 2 what the interpreter made of it. */
        for (int i = 0; i < 4; i++) start_s[i] = rnd() & 15;
        for (int i = 0; i < 8; i++) start_r[i] = rnd() & 7 ? rnd() : rnd() & 3;
        start_r[SP] = (rnd() & 0x7FFE) + 0x4100;
        start_r[CX] &= 0xFF1F;
        start_flags = (rnd() & (CF | ZF | SF | OF | AF | PF)) | (rnd() & 15 ? 0 : DF);
        u8 *code = memory + BANK + start_s[CS] * 16 + 0x4000, *end = program(code);
        *end = 0xF4;
        int answer = both(1);
        if (answer == 2) continue;
        good++;
        if (answer || (good & 63) == 0) {
            put_text(0, 0, "GOOD          BLOCKS          FLUSH");
            put_hex(0, 5, good, 8); put_hex(0, 21, translated, 8); put_hex(0, 36, flushes, 4);
            draw_rows();
        }
        if (!answer) continue;
        /* Which instruction is the first? End the program behind each of them. */
        int k = 1;
        for (; path[k]; k++) {
            u8 *stop_at = memory + BANK + start_s[CS] * 16 + path[k], old = *stop_at;
            *stop_at = 0xF4;
            int r = both(0);
            *stop_at = old;
            if (r == 1) break;
        }
        put_text(2, 0, "DIFFERENT AFTER ");
        put_hex(2, 16, path[k - 1], 4);
        for (int i = 0; code + i <= end; i++) put_hex(3 + (u16)((u16)i / (u16)13), (u16)((u16)i % (u16)13) * 3, code[i], 2);
        put_text(9, 0, "AX   CX   DX   BX   SP   BP   SI   DI");
        for (int i = 0; i < 8; i++) { put_hex(10, i * 5, start_r[i], 4); put_hex(12, i * 5, result[0][i], 4); put_hex(13, i * 5, result[1][i], 4); }
        put_text(15, 0, "ES   CS   SS   DS   IP   FLAGS");
        for (int i = 0; i < 4; i++) put_hex(16, i * 5, start_s[i], 4);
        put_hex(16, 25, start_flags, 4);
        for (int i = 0; i < 6; i++) { put_hex(17, i * 5, result[0][8 + i], 4); put_hex(18, i * 5, result[1][8 + i], 4); }
        if (bad) {
            u32 a = (const u8 *)bad - memory;
            put_text(20, 0, "MEMORY AT"); put_hex(20, 10, a, 5);
            put_hex(21, 0, *(const u32 *)(memory + BANK + a), 8); put_hex(21, 10, *(const u32 *)(memory + 2 * BANK + a), 8); put_hex(21, 20, *bad, 8);
        }
        draw_rows();
        for (;;) {}
    }
}
