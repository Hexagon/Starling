#include "cpu.h"

struct cpu cpu;
#ifdef TEST
int wrapped;
#define NOTE(o) if ((u16)(o) == 0xFFFF) wrapped = 1
#else
#define NOTE(o)
#endif

/* GCC makes a word of two bytes, but the 68000 stops at one on an odd address. */
#define BYTE volatile u8

#define C (&cpu)
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define R8(n) (((u8 *)C->r)[((n) & 3) * 2 + (((n) >> 2) ^ 1)])
#else
#define R8(n) (((u8 *)C->r)[((n) & 3) * 2 + ((n) >> 2)])
#endif

#define WORD(p) ((u16)(((const BYTE *)(p))[0] | ((const BYTE *)(p))[1] << 8))

#if defined TEST && defined TRANSLATE
/* The tests keep copies above 64 KB. */
#define BANK(a) if ((a) >= 0xFFFF) wrapped = 1
#else
#define BANK(a)
#endif
static inline u8 rb(u32 a) { BANK(a); return a < MEM_SIZE ? C->mem[a] : far_read(a & 0xFFFFF); }
#ifdef TRANSLATE
/* The 64 parts of the map repeat, so this is only a first look. */
#define WRITTEN(a) if (C->map[((u16)(a) + (u16)MEM_LOW) >> 8]) code_written(a)
#define MEM_LOW (0x1000000u - MEM_SIZE)
#else
#define WRITTEN(a)
#endif
static inline void wb(u32 a, u8 v) { BANK(a); if (a < MEM_SIZE) { C->mem[a] = v; WRITTEN(a); } else far_write(a & 0xFFFFF, v); }
static u16 far16(u32 a) { u16 l = rb(a); return l | rb(a + 1) << 8; }
static inline u16 rw(u32 a) {
    BANK(a);
    if (a < MEM_SIZE - 1) { const BYTE *p = C->mem + a; return p[0] | p[1] << 8; }
    return far16(a);
}
static inline void ww(u32 a, u16 v) {
    BANK(a);
    if (a < MEM_SIZE - 1) { BYTE *p = C->mem + a; p[0] = v; p[1] = v >> 8; WRITTEN(a); }
    else { wb(a, v); wb(a + 1, v >> 8); }
}

static u8 parity(u8 v) { v ^= v >> 4; return !((0x6996 >> (v & 15)) & 1); }
#define ZERO (C->forced ? (C->fixed & ZF) != 0 : C->res == 0)
#define SIGN (C->forced ? (C->fixed & SF) != 0 : C->res < 0)
#define PAR (C->forced ? (C->fixed & PF) != 0 : parity(C->res))
#define CARRY (C->carry != 0)
#define OVER (C->over < 0)

u16 cpu_flags(void) {
    return 0xF002 | C->other | (CARRY ? CF : 0) | (PAR ? PF : 0) | (C->aux & AF) |
           (ZERO ? ZF : 0) | (SIGN ? SF : 0) | (OVER ? OF : 0);
}
void cpu_set_flags(u16 f) {
    C->carry = f & CF;
    C->aux = f & AF;
    C->over = f & OF ? -1 : 0;
    C->other = f & (TF | IF | DF);
    C->fixed = f;
    C->forced = 1;
}
void cpu_segment(int n, u16 v) {
    C->s[n] = v;
    C->base[n] = (u32)v << 4;
#ifdef TRANSLATE
    C->host[n] = (u32)C->mem + C->base[n];
#endif
    if (n == DS) C->ds = C->base[DS];
    if (n == SS) C->ss = C->base[SS];
}
void cpu_reset(u8 *mem) {
    C->mem = mem;
    for (int i = 0; i < 8; i++) C->r[i] = 0;
    for (int i = 0; i < 4; i++) cpu_segment(i, 0);
    C->ip = C->halted = 0;
    cpu_set_flags(0);
}

static inline void push(u16 v) { u16 sp = C->r[SP] -= 2; NOTE(sp); ww(C->base[SS] + sp, v); }
static inline u16 pop(void) { u16 sp = C->r[SP]; NOTE(sp); C->r[SP] = sp + 2; return rw(C->base[SS] + sp); }

void cpu_interrupt(int n) {
    push(cpu_flags());
    C->other &= ~(IF | TF);
    push(C->s[CS]);
    push(C->ip);
    C->ip = rw(n * 4);
    cpu_segment(CS, rw(n * 4 + 2));
    C->halted = 0;
}

#define RESULT(v) (C->res = (v), C->forced = 0)

/* Sums: 0 ADD, 1 OR, 2 ADC, 3 SBB, 4 AND, 5 SUB, 6 XOR, 7 CMP */
#define ADDER(T, S, BITS, X, Y, IN) { u32 q = (u32)(X) + (Y) + (IN); T z = q; \
    C->carry = q >> BITS; C->aux = (X) ^ (Y) ^ z; \
    C->over = (s16)((((X) ^ z) & ((Y) ^ z)) << (16 - BITS)); RESULT((S)z); return z; }
#define TAKER(T, S, BITS, X, Y, IN) { u32 q = (u32)(X) - (Y) - (IN); T z = q; \
    C->carry = (q >> BITS) & 1; C->aux = (X) ^ (Y) ^ z; \
    C->over = (s16)((((X) ^ (Y)) & ((X) ^ z)) << (16 - BITS)); RESULT((S)z); return z; }
#define LOGIC(S, v) { C->carry = 0; C->aux = 0; C->over = 0; RESULT((S)(v)); return v; }
static u8 add8(u8 x, u8 y, int c) ADDER(u8, s8, 8, x, y, c)
static u8 sub8(u8 x, u8 y, int c) TAKER(u8, s8, 8, x, y, c)
static u16 add16(u16 x, u16 y, int c) ADDER(u16, s16, 16, x, y, c)
static u16 sub16(u16 x, u16 y, int c) TAKER(u16, s16, 16, x, y, c)
static u8 log8(u8 v) LOGIC(s8, v)
static u16 log16(u16 v) LOGIC(s16, v)
static inline u8 alu8(int op, u8 x, u8 y) {
    switch (op) {
    case 0: return add8(x, y, 0);
    case 1: return log8(x | y);
    case 2: return add8(x, y, CARRY);
    case 3: return sub8(x, y, CARRY);
    case 4: return log8(x & y);
    case 6: return log8(x ^ y);
    default: return sub8(x, y, 0);
    }
}
static inline u16 alu16(int op, u16 x, u16 y) {
    switch (op) {
    case 0: return add16(x, y, 0);
    case 1: return log16(x | y);
    case 2: return add16(x, y, CARRY);
    case 3: return sub16(x, y, CARRY);
    case 4: return log16(x & y);
    case 6: return log16(x ^ y);
    default: return sub16(x, y, 0);
    }
}
static u16 inc16(u16 x) { u16 c = C->carry; x = add16(x, 1, 0); C->carry = c; return x; }
static u16 dec16(u16 x) { u16 c = C->carry; x = sub16(x, 1, 0); C->carry = c; return x; }

/* Shifts, a bit at a time as the 8088 does it */
static u16 shift(int op, u16 v, int n, int wide) {
    u16 top = wide ? 0x8000 : 0x80, mask = wide ? 0xFFFF : 0xFF, old = v, c;
    if (n == 0) return v;
    while (n--) {
        old = v;
        c = CARRY;
        switch (op) {
        case 0: C->carry = v & top; v = v << 1 | (C->carry != 0); break;
        case 1: C->carry = v & 1; v = v >> 1 | (C->carry ? top : 0); break;
        case 2: C->carry = v & top; v = v << 1 | c; break;
        case 3: C->carry = v & 1; v = v >> 1 | (c ? top : 0); break;
        case 5: C->carry = v & 1; v >>= 1; break;
        case 7: C->carry = v & 1; v = v >> 1 | (v & top); break;
        default: C->carry = v & top; v <<= 1; break;
        }
        v &= mask;
    }
    C->over = (v ^ old) & top ? -1 : 0;
    if (op > 3) { RESULT(wide ? (s16)v : (s8)v); C->aux = 0; }
    return v;
}

/* Division without the library: the 68000 divides 32 by 16 bits, with a check first. */
static int divide(u32 n, u16 d, u16 *q, u16 *r) {
    if (d == 0 || (n >> 16) >= d) return 0;
#ifdef __m68k__
    __asm__("divu.w %1, %0" : "+d"(n) : "d"(d) : "cc");
    *q = n; *r = n >> 16;
#else
    *q = n / d; *r = n % d;
#endif
    return 1;
}

static int is_true(int n) {
    int t;
    switch (n >> 1 & 7) {
    case 0: t = OVER; break;
    case 1: t = CARRY; break;
    case 2: t = ZERO; break;
    case 3: t = CARRY || ZERO; break;
    case 4: t = SIGN; break;
    case 5: t = PAR; break;
    case 6: t = SIGN != OVER; break;
    default: t = ZERO || SIGN != OVER; break;
    }
    return t ^ (n & 1);
}

/* String instructions; `repeat` is 0, F2 or F3 */
static void strings(int op, int repeat, u32 from) {
    int wide = op & 1, step = C->other & DF ? -1 - wide : 1 + wide;
    u16 si = C->r[SI], di = C->r[DI], n = repeat ? C->r[CX] : 1;
    u32 to = C->base[ES];
    while (n) {
        n--;
        switch (op) {
        case 0xA4: wb(to + di, rb(from + si)); si += step; di += step; break;
        case 0xA5: NOTE(si); NOTE(di); ww(to + di, rw(from + si)); si += step; di += step; break;
        case 0xA6: sub8(rb(from + si), rb(to + di), 0); si += step; di += step; break;
        case 0xA7: NOTE(si); NOTE(di); sub16(rw(from + si), rw(to + di), 0); si += step; di += step; break;
        case 0xAA: wb(to + di, R8(0)); di += step; break;
        case 0xAB: NOTE(di); ww(to + di, C->r[AX]); di += step; break;
        case 0xAC: R8(0) = rb(from + si); si += step; break;
        case 0xAD: NOTE(si); C->r[AX] = rw(from + si); si += step; break;
        case 0xAE: sub8(R8(0), rb(to + di), 0); di += step; break;
        case 0xAF: NOTE(di); sub16(C->r[AX], rw(to + di), 0); di += step; break;
        }
        if (repeat && ((op & 0xF6) == 0xA6) && ZERO != (repeat & 1)) break;
    }
    C->r[SI] = si;
    C->r[DI] = di;
    if (repeat) C->r[CX] = n;
}

static u32 address;               /* of the operand in memory */
static const u8 *effective(const u8 *pc, u8 m) {
    u16 o, *r = C->r;
    u32 seg = C->ds;
    switch (m & 7) {
    case 0: o = r[BX] + r[SI]; break;
    case 1: o = r[BX] + r[DI]; break;
    case 2: o = r[BP] + r[SI]; seg = C->ss; break;
    case 3: o = r[BP] + r[DI]; seg = C->ss; break;
    case 4: o = r[SI]; break;
    case 5: o = r[DI]; break;
    case 6:
        if (m < 0x40) { o = WORD(pc); pc += 2; }
        else { o = r[BP]; seg = C->ss; }
        break;
    default: o = r[BX]; break;
    }
    if (m & 0x80) { o += WORD(pc); pc += 2; }
    else if (m & 0x40) {
#ifdef TEST
        s32 sum = o + (s8)*pc;    /* translated code does not start again at 0 here */
        if (sum < 0 || sum > 0xFFFE) wrapped = 1;
#endif
        o += (s8)*pc++;
    }
    NOTE(o);
    address = seg + o;
    return pc;
}

/* Code above the memory is copied here piece by piece. */
static u8 window[32];

#define IMM8 (*pc++)
#define IMM16 (pc += 2, WORD(pc - 2))
#define MODRM m = *pc++; if (m < 0xC0) pc = effective(pc, m)
#define REG (m >> 3 & 7)
#define GET8 (m < 0xC0 ? rb(address) : R8(m & 7))
#define GET16 (m < 0xC0 ? rw(address) : C->r[m & 7])
#define PUT8(v) do { u8 t_ = (v); if (m < 0xC0) wb(address, t_); else R8(m & 7) = t_; } while (0)
#define PUT16(v) do { u16 t_ = (v); if (m < 0xC0) ww(address, t_); else C->r[m & 7] = t_; } while (0)
#define SAVE (C->ip += pc - start)
#define JUMP goto fetch

/* Return at the next jump that is taken. */
static u8 to_jump;
void cpu_run_to_jump(void) {
    to_jump = 1;
    cpu_run(1000);
    to_jump = 0;
}

void cpu_run(u32 count) {
    u8 is_first = 1;
    const u8 *pc, *start;
    u8 m;
    u16 v;
    u32 a;
fetch:
    if (count == 0 || C->halted || (to_jump && !is_first)) return;
    is_first = 0;
    a = (C->base[CS] + C->ip) & 0xFFFFF;
    if (a < MEM_SIZE) pc = C->mem + a;
    else {
        for (int i = 0; i < 16; i++) window[i] = far_read((a + i) & 0xFFFFF);
        pc = window;
    }
    start = pc;
    for (;;) {
        if (count-- == 0) { SAVE; return; }
        /* Never far behind what the segment or the window has */
        u8 op = *pc++;
        switch (op) {
#define SUMS(n) \
        case n * 8: MODRM; v = alu8(n, GET8, R8(REG)); if (n != 7) PUT8(v); break; \
        case n * 8 + 1: MODRM; v = alu16(n, GET16, C->r[REG]); if (n != 7) PUT16(v); break; \
        case n * 8 + 2: MODRM; v = alu8(n, R8(REG), GET8); if (n != 7) R8(REG) = v; break; \
        case n * 8 + 3: MODRM; v = alu16(n, C->r[REG], GET16); if (n != 7) C->r[REG] = v; break; \
        case n * 8 + 4: v = alu8(n, R8(0), IMM8); if (n != 7) R8(0) = v; break; \
        case n * 8 + 5: v = IMM16; v = alu16(n, C->r[AX], v); if (n != 7) C->r[AX] = v; break;
        SUMS(0) SUMS(1) SUMS(2) SUMS(3) SUMS(4) SUMS(5) SUMS(6) SUMS(7)
        case 0x06: push(C->s[ES]); break;
        case 0x0E: push(C->s[CS]); break;
        case 0x16: push(C->s[SS]); break;
        case 0x1E: push(C->s[DS]); break;
        case 0x07: cpu_segment(ES, pop()); break;
        case 0x17: cpu_segment(SS, pop()); break;
        case 0x1F: cpu_segment(DS, pop()); break;
        case 0x26: case 0x2E: case 0x36: case 0x3E: {
            /* One instruction with another segment */
            C->ds = C->ss = C->base[op >> 3 & 3];
            SAVE;
            cpu_run(1);
            C->ds = C->base[DS];
            C->ss = C->base[SS];
            JUMP;
        }
        case 0x27: case 0x2F: {
            u8 al = R8(0), old = al, c = CARRY, add = 0;
            u8 most = C->aux & AF ? 0x9F : 0x99;
            if ((al & 15) > 9 || C->aux & AF) { add = 6; C->aux = AF; } else C->aux = 0;
            if (old > most || c) { add += 0x60; c = 1; } else c = 0;
            al = op == 0x27 ? al + add : al - add;
            R8(0) = al;
            RESULT((s8)al);
            C->carry = c;
            break;
        }
        case 0x37: case 0x3F:
            if ((R8(0) & 15) > 9 || C->aux & AF) {
                if (op == 0x37) { R8(0) += 6; R8(4)++; } else { R8(0) -= 6; R8(4)--; }
                C->aux = AF; C->carry = 1;
            } else { C->aux = 0; C->carry = 0; }
            R8(0) &= 15;
            break;
        case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:
            C->r[op & 7] = inc16(C->r[op & 7]); break;
        case 0x48: case 0x49: case 0x4A: case 0x4B: case 0x4C: case 0x4D: case 0x4E: case 0x4F:
            C->r[op & 7] = dec16(C->r[op & 7]); break;
        case 0x54: push(C->r[SP] - 2); break;
        case 0x50: case 0x51: case 0x52: case 0x53: case 0x55: case 0x56: case 0x57:
            push(C->r[op & 7]); break;
        case 0x58: case 0x59: case 0x5A: case 0x5B: case 0x5C: case 0x5D: case 0x5E: case 0x5F:
            v = pop(); C->r[op & 7] = v; break;
        case 0x60: case 0x61: case 0x62: case 0x63: case 0x64: case 0x65: case 0x66: case 0x67:
        case 0x68: case 0x69: case 0x6A: case 0x6B: case 0x6C: case 0x6D: case 0x6E: case 0x6F:
        case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77:
        case 0x78: case 0x79: case 0x7A: case 0x7B: case 0x7C: case 0x7D: case 0x7E: case 0x7F: {
            s8 far = IMM8;
            if (is_true(op)) { SAVE; C->ip += far; JUMP; }
            break;
        }
        case 0x80: case 0x82: MODRM; v = alu8(REG, GET8, *pc); pc++; if (REG != 7) PUT8(v); break;
        case 0x81: { MODRM; u16 y = IMM16; v = alu16(REG, GET16, y); if (REG != 7) PUT16(v); break; }
        case 0x83: { MODRM; u16 y = (s8)IMM8; v = alu16(REG, GET16, y); if (REG != 7) PUT16(v); break; }
        case 0x84: MODRM; log8(GET8 & R8(REG)); break;
        case 0x85: MODRM; log16(GET16 & C->r[REG]); break;
        case 0x86: MODRM; v = GET8; PUT8(R8(REG)); R8(REG) = v; break;
        case 0x87: MODRM; v = GET16; PUT16(C->r[REG]); C->r[REG] = v; break;
        case 0x88: MODRM; PUT8(R8(REG)); break;
        case 0x89: MODRM; PUT16(C->r[REG]); break;
        case 0x8A: MODRM; R8(REG) = GET8; break;
        case 0x8B: MODRM; C->r[REG] = GET16; break;
        case 0x8C: MODRM; PUT16(C->s[REG & 3]); break;
        case 0x8D: { u32 ds = C->ds, ss = C->ss; C->ds = C->ss = 0;
            MODRM; C->r[REG] = address; C->ds = ds; C->ss = ss; break; }
        case 0x8E: MODRM; v = GET16; cpu_segment(REG & 3, v);
            if ((REG & 3) == CS) { SAVE; JUMP; } break;
        case 0x8F: { v = pop(); MODRM; PUT16(v); break; }
        case 0x90: break;
        case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97:
            v = C->r[AX]; C->r[AX] = C->r[op & 7]; C->r[op & 7] = v; break;
        case 0x98: C->r[AX] = (s8)R8(0); break;
        case 0x99: C->r[DX] = (s16)C->r[AX] < 0 ? 0xFFFF : 0; break;
        case 0x9A: { v = IMM16; u16 s = IMM16; SAVE; push(C->s[CS]); push(C->ip);
            C->ip = v; cpu_segment(CS, s); JUMP; }
        case 0x9B: break;
        case 0x9C: push(cpu_flags()); break;
        case 0x9D: cpu_set_flags(pop()); break;
        case 0x9E: { s16 o = C->over; u16 other = C->other; cpu_set_flags(R8(4)); C->over = o; C->other = other; break; }
        case 0x9F: R8(4) = cpu_flags(); break;
        case 0xA0: v = IMM16; R8(0) = rb(C->ds + v); break;
        case 0xA1: v = IMM16; NOTE(v); C->r[AX] = rw(C->ds + v); break;
        case 0xA2: v = IMM16; wb(C->ds + v, R8(0)); break;
        case 0xA3: v = IMM16; NOTE(v); ww(C->ds + v, C->r[AX]); break;
        case 0xA8: log8(R8(0) & IMM8); break;
        case 0xA9: v = IMM16; log16(C->r[AX] & v); break;
        case 0xA4: case 0xA5: case 0xA6: case 0xA7: case 0xAA: case 0xAB:
        case 0xAC: case 0xAD: case 0xAE: case 0xAF: strings(op, 0, C->ds); break;
        case 0xB0: case 0xB1: case 0xB2: case 0xB3: case 0xB4: case 0xB5: case 0xB6: case 0xB7:
            R8(op & 7) = IMM8; break;
        case 0xB8: case 0xB9: case 0xBA: case 0xBB: case 0xBC: case 0xBD: case 0xBE: case 0xBF:
            C->r[op & 7] = IMM16; break;
        case 0xC0: case 0xC2: v = IMM16; C->ip = pop(); C->r[SP] += v; JUMP;
        case 0xC1: case 0xC3: C->ip = pop(); JUMP;
        case 0xC4: case 0xC5: MODRM; NOTE(address + 2 - C->ds); NOTE(address + 2 - C->ss);
            C->r[REG] = rw(address); cpu_segment(op == 0xC4 ? ES : DS, rw(address + 2)); break;
        case 0xC6: MODRM; v = IMM8; PUT8(v); break;
        case 0xC7: { MODRM; u16 y = IMM16; PUT16(y); break; }
        case 0xC8: case 0xCA: v = IMM16; C->ip = pop(); cpu_segment(CS, pop()); C->r[SP] += v; JUMP;
        case 0xC9: case 0xCB: C->ip = pop(); cpu_segment(CS, pop()); JUMP;
        case 0xCC: SAVE; cpu_interrupt(3); JUMP;
        case 0xCD: v = IMM8; SAVE; cpu_interrupt(v); JUMP;
        case 0xCE: if (OVER) { SAVE; cpu_interrupt(4); JUMP; } break;
        case 0xCF: C->ip = pop(); cpu_segment(CS, pop()); cpu_set_flags(pop()); JUMP;
        case 0xD0: MODRM; v = shift(REG, GET8, 1, 0); PUT8(v); break;
        case 0xD1: MODRM; v = shift(REG, GET16, 1, 1); PUT16(v); break;
        case 0xD2: MODRM; v = shift(REG, GET8, R8(1), 0); PUT8(v); break;
        case 0xD3: MODRM; v = shift(REG, GET16, R8(1), 1); PUT16(v); break;
        case 0xD4: { u8 d = IMM8; u16 q, r;
            if (!divide(R8(0), d, &q, &r)) { SAVE; cpu_interrupt(0); JUMP; }
            R8(4) = q; R8(0) = r; log8(r); break; }
        case 0xD5: v = IMM8; R8(0) += R8(4) * v; R8(4) = 0; log8(R8(0)); break;
        case 0xD6: R8(0) = CARRY ? 0xFF : 0; break;
        case 0xD7: v = C->r[BX] + R8(0); R8(0) = rb(C->ds + v); break;
        case 0xD8: case 0xD9: case 0xDA: case 0xDB: case 0xDC: case 0xDD: case 0xDE: case 0xDF:
            MODRM; break;
        case 0xE0: case 0xE1: case 0xE2: case 0xE3: {
            s8 far = IMM8;
            int yes = op == 0xE3 ? C->r[CX] == 0 : --C->r[CX] != 0;
            if (op == 0xE0) yes = yes && !ZERO;
            if (op == 0xE1) yes = yes && ZERO;
            if (yes) { SAVE; C->ip += far; JUMP; }
            break;
        }
        case 0xE4: v = IMM8; R8(0) = port_in(v); break;
        case 0xE5: v = IMM8; R8(0) = port_in(v); R8(4) = port_in(v + 1); break;
        case 0xE6: v = IMM8; port_out(v, R8(0)); break;
        case 0xE7: v = IMM8; port_out(v, R8(0)); port_out(v + 1, R8(4)); break;
        case 0xE8: v = IMM16; SAVE; push(C->ip); C->ip += v; JUMP;
        case 0xE9: v = IMM16; SAVE; C->ip += v; JUMP;
        case 0xEA: { v = IMM16; u16 s = IMM16; C->ip = v; cpu_segment(CS, s); JUMP; }
        case 0xEB: { s8 far = IMM8; SAVE; C->ip += far; JUMP; }
        case 0xEC: R8(0) = port_in(C->r[DX]); break;
        case 0xED: v = C->r[DX]; R8(0) = port_in(v); R8(4) = port_in(v + 1); break;
        case 0xEE: port_out(C->r[DX], R8(0)); break;
        case 0xEF: v = C->r[DX]; port_out(v, R8(0)); port_out(v + 1, R8(4)); break;
        case 0xF0: count++; break;
        case 0xF1: v = IMM8; SAVE; bios(v); JUMP;
        case 0xF2: case 0xF3: {
            u32 from = C->ds;
            u8 next = IMM8;
            while ((next & 0xE7) == 0x26) { from = C->base[next >> 3 & 3]; next = IMM8; }
            if ((next >= 0xA4 && next <= 0xA7) || (next >= 0xAA && next <= 0xAF)) strings(next, op, from);
            else pc--;
            break;
        }
        case 0xF4: C->halted = 1; SAVE; return;
        case 0xF5: C->carry = !CARRY; break;
        case 0xF6: {
            MODRM; u8 x = GET8;
            switch (REG) {
            case 0: case 1: log8(x & IMM8); break;
            case 2: PUT8(~x); break;
            case 3: PUT8(sub8(0, x, 0)); break;
            case 4: v = C->r[AX] = R8(0) * x; C->carry = v >> 8; C->over = v >> 8 ? -1 : 0; break;
            case 5: v = C->r[AX] = (s8)R8(0) * (s8)x; C->carry = (s16)v != (s8)v; C->over = C->carry ? -1 : 0; break;
            case 6: { u16 q, r;
                if (!divide(C->r[AX], x, &q, &r) || q > 255) { SAVE; cpu_interrupt(0); JUMP; }
                R8(0) = q; R8(4) = r; break; }
            default: { u16 q, r; s16 n = C->r[AX]; s8 d = x;
                if (!divide(n < 0 ? (u16)-n : n, d < 0 ? (u8)-d : d, &q, &r) || q > 127) { SAVE; cpu_interrupt(0); JUMP; }
                R8(0) = (n < 0) != (d < 0) ? -q : q; R8(4) = n < 0 ? -r : r; break; }
            }
            break;
        }
        case 0xF7: {
            MODRM; u16 x = GET16;
            switch (REG) {
            case 0: case 1: v = IMM16; log16(x & v); break;
            case 2: PUT16(~x); break;
            case 3: PUT16(sub16(0, x, 0)); break;
            case 4: a = (u32)C->r[AX] * x; C->r[AX] = a; C->r[DX] = a >> 16;
                C->carry = a >> 16; C->over = a >> 16 ? -1 : 0; break;
            case 5: a = (s32)(s16)C->r[AX] * (s16)x; C->r[AX] = a; C->r[DX] = a >> 16;
                C->carry = (s32)a != (s16)a; C->over = C->carry ? -1 : 0; break;
            case 6: { u16 q, r;
                if (!divide((u32)C->r[DX] << 16 | C->r[AX], x, &q, &r)) { SAVE; cpu_interrupt(0); JUMP; }
                C->r[AX] = q; C->r[DX] = r; break; }
            default: { u16 q, r; s32 n = (u32)C->r[DX] << 16 | C->r[AX]; s16 d = x;
                if (!divide(n < 0 ? -(u32)n : (u32)n, d < 0 ? -d : d, &q, &r) || q > 0x7FFF) { SAVE; cpu_interrupt(0); JUMP; }
                C->r[AX] = (n < 0) != (d < 0) ? -q : q; C->r[DX] = n < 0 ? -r : r; break; }
            }
            break;
        }
        case 0xF8: C->carry = 0; break;
        case 0xF9: C->carry = 1; break;
        case 0xFA: C->other &= ~IF; break;
        case 0xFB: C->other |= IF; break;
        case 0xFC: C->other &= ~DF; break;
        case 0xFD: C->other |= DF; break;
        case 0xFE: { MODRM; u16 c = C->carry; v = REG & 1 ? sub8(GET8, 1, 0) : add8(GET8, 1, 0);
            C->carry = c; PUT8(v); break; }
        case 0xFF:
            MODRM;
            switch (REG) {
            case 0: PUT16(inc16(GET16)); break;
            case 1: PUT16(dec16(GET16)); break;
            case 2: v = GET16; SAVE; push(C->ip); C->ip = v; JUMP;
            case 3: { v = rw(address); u16 s = rw(address + 2); SAVE; push(C->s[CS]); push(C->ip);
                C->ip = v; cpu_segment(CS, s); JUMP; }
            case 4: C->ip = GET16; JUMP;
            case 5: v = rw(address); cpu_segment(CS, rw(address + 2)); C->ip = v; JUMP;
            default: v = GET16; if (m == 0xF4) v -= 2; push(v); break;
            }
            break;
        case 0x0F: cpu_segment(CS, pop()); SAVE; JUMP;
        }
        if (start == window || (u16)(C->ip + (pc - start)) < C->ip) { SAVE; JUMP; }
    }
}
