/* Makes 68000 code of 8088 code while it runs.

   Code that runs often is translated in blocks: from a place that is jumped to, on through
   jumps that are not taken, up to a jump that always is. What is rare is left to the
   interpreter in cpu.c, one instruction at a time.

   Registers in translated code. The upper halves of D2 to D7, A2 are always 0.
     D2 AX   D3 CX   D4 DX   D5 BX   D6 SI   D7 DI   A2 BP
     A3 segment DS   A4 segment SS   A5 struct cpu
     A6 where SS:SP is              D0, D1, A0, A1 are free

   Flags are in the 68000 only until the next instruction. If something needs them later,
   they are kept in cpu.sr. The flags P and A do not exist here: who asks for them soon is
   found, and then the interpreter makes them. */
#include "pc.h"
#ifdef TRANSLATE

#define CACHE_WORDS 14336
#define BLOCKS 512                /* a power of two */
#define MOST 28                   /* instructions of a block */
u32 written_at;
u8 often = 12;                    /* after so many visits, a place is translated */

u8 code_bits[MEM_SIZE / 32];
static u16 cache[CACHE_WORDS];
static u16 *out = cache;
struct { u32 where; void *code; } blocks[BLOCKS];
u8 blocks_mode[BLOCKS];
static struct { u32 from; u16 size; } parts[BLOCKS];      /* of the memory, that a block is made of */
static u8 visits[1024];
u32 translated, flushes, interpreted;

/* console/enter.s */
void enter(void *code);
extern u8 link_[], leave_[], interpret_[], find_[], written_[], far_[], load_ds_[], load_es_[];
_Static_assert(__builtin_offsetof(struct cpu, base) == 330 && __builtin_offsetof(struct cpu, map) == 60 &&
               __builtin_offsetof(struct cpu, ds) == 346, "console/enter.s has these numbers");

#define HASH(ip) (((ip) ^ (ip) >> 9) & (BLOCKS - 1))
enum { DS_SAFE = 1, ES_SAFE = 2, DOWNWARD = 4 };

static u8 mode_now(void) {
    return (cpu.base[DS] < MEM_SIZE ? DS_SAFE : 0) | (cpu.base[ES] < MEM_SIZE ? ES_SAFE : 0) |
           (cpu.other & DF ? DOWNWARD : 0);
}

static void flush(void) {
    flushes++;
    out = cache;
    for (int i = 0; i < BLOCKS; i++) { blocks[i].where = 0xFFFFFFFF; parts[i].size = 0; }
    for (int i = 0; i < 256; i++) cpu.map[i] = 0;
    u32 *b = (u32 *)code_bits;
    for (unsigned i = 0; i < sizeof code_bits / 4; i++) *b++ = 0;
    cpu.patch = 0;
    cpu.flushed = 1;
}

/* A block is no longer right. Others jump to it directly, so its beginning becomes a way out. */
static void forget(int n) {
    u16 *code = blocks[n].code;
    if (blocks[n].where == 0xFFFFFFFF) return;
    code[0] = 0x4EB9;
    code[1] = (u32)leave_ >> 16;
    code[2] = (u32)leave_;
    code[3] = blocks[n].where;
    blocks[n].where = 0xFFFFFFFF;
    parts[n].size = 0;
    cpu.flushed = 1;
}

/* The memory from a to end is new. */
static void forget_part(u32 a, u32 end) {
    a &= ~3u;
    end = (end + 3) & ~3u;
    if (cpu.patch) cpu.patch = 0;
    for (int n = 0; n < BLOCKS; n++) {
        u32 from = parts[n].from;
        if (parts[n].size && from < end && from + parts[n].size > a) forget(n);
    }
    for (u32 p = a; p < end; p += 4) {
        if (!(p & 31) && p + 32 <= end) { code_bits[p >> 5] = 0; p += 28; }
        else code_bits[p >> 5] &= ~(1 << (p >> 2 & 7));
    }
}

#define HAS_CODE(a) (code_bits[(a) >> 5] >> ((a) >> 2 & 7) & 1)
void code_written(u32 a) {
    if (a >= MEM_SIZE - 1) return;
    if (HAS_CODE(a) || HAS_CODE(a + 1)) forget_part(a, a + 2);
}
void code_changed(u32 a, u32 size) {
    if (a >= MEM_SIZE) return;
    u32 end = a + size;
    if (end > MEM_SIZE) end = MEM_SIZE;
    for (u32 p = a & ~31u; p < end; p += 32) if (code_bits[p >> 5]) { forget_part(a, end); return; }
}

/* --- What an instruction is ----------------------------------------------- */
enum { FC = 1, FZ = 2, FS = 4, FO = 8, FP = 16, FA = 32, ALL = 63, MAIN = 15, RARE = 48 };
enum { NEXT, COND, JMP, CALL, RET, OTHER };       /* where it goes */
struct ins {
    u16 ip, next, imm, disp;
    u16 target;
    u8 op, m, seg;                /* seg: 0-3 with a prefix, or 0xFF */
    u8 uses, defs, live;          /* flags; live: that somebody needs after it */
    u8 flow, is_rep;
};

static const u8 cond_uses[8] = { FO, FC, FZ, FC | FZ, FS, FP, FS | FO, FZ | FS | FO };

static void decode(struct ins *i, u16 ip) {
    const u8 *code = cpu.mem + cpu.base[CS];
    i->ip = ip;
    i->seg = 0xFF;
    i->is_rep = 0;
    i->flow = NEXT;
    i->uses = i->defs = 0;
    u8 op = code[ip++];
    while ((op & 0xE7) == 0x26) { i->seg = op >> 3 & 3; op = code[ip++]; }
    if (op == 0xF2 || op == 0xF3) { i->is_rep = op; op = code[ip++]; }
    i->op = op;
    u8 has_m = 0, imm = 0;
    if (op < 0x40) {
        u8 kind = op & 7;
        if (kind < 6) {
            u8 sum = op >> 3;
            has_m = kind < 4;
            if (kind == 4) imm = 1;
            if (kind == 5) imm = 2;
            i->defs = ALL;
            if (sum == 2 || sum == 3) i->uses = FC;
        } else if (op >= 0x27 && kind == 7) { i->uses = FC | FA; i->defs = op < 0x30 ? ALL & ~FO : FC | FA; }
    } else if (op < 0x50) i->defs = ALL & ~FC;
    else if (op < 0x60) {}
    else if (op < 0x80) { imm = 1; i->flow = COND; i->uses = cond_uses[op >> 1 & 7]; }
    else if (op < 0x90) {
        has_m = 1;
        if (op < 0x84) imm = op == 0x81 ? 2 : 1;
        if (op < 0x86) i->defs = ALL;
    } else switch (op) {
    case 0x9A: imm = 4; i->flow = OTHER; break;
    case 0x9C: i->uses = ALL; break;
    case 0x9D: i->defs = ALL; break;
    case 0x9E: i->defs = ALL & ~FO; break;
    case 0x9F: i->uses = ALL & ~FO; break;
    case 0xA0: case 0xA1: case 0xA2: case 0xA3: imm = 2; break;
    case 0xA6: case 0xA7: case 0xAE: case 0xAF: i->defs = ALL; if (i->is_rep) { i->uses = MAIN; } break;
    case 0xA8: imm = 1; i->defs = ALL; break;
    case 0xA9: imm = 2; i->defs = ALL; break;
    case 0xB0: case 0xB1: case 0xB2: case 0xB3: case 0xB4: case 0xB5: case 0xB6: case 0xB7: imm = 1; break;
    case 0xB8: case 0xB9: case 0xBA: case 0xBB: case 0xBC: case 0xBD: case 0xBE: case 0xBF: imm = 2; break;
    case 0xC2: imm = 2; i->flow = RET; i->uses = MAIN; break;
    case 0xC3: i->flow = RET; i->uses = MAIN; break;
    case 0xC4: case 0xC5: has_m = 1; break;
    case 0xC6: has_m = 1; imm = 1; break;
    case 0xC7: has_m = 1; imm = 2; break;
    case 0xD0: case 0xD1: has_m = 1; break;
    case 0xD2: case 0xD3: has_m = 1; i->uses = MAIN; i->defs = ALL; break;
    case 0xD4: case 0xD5: imm = 1; i->defs = ALL; break;
    case 0xD6: i->uses = FC; break;
    case 0xD8: case 0xD9: case 0xDA: case 0xDB: case 0xDC: case 0xDD: case 0xDE: case 0xDF: has_m = 1; break;
    case 0xE0: case 0xE1: i->uses = FZ; /* fall through */
    case 0xE2: case 0xE3: imm = 1; i->flow = COND; break;
    case 0xE4: case 0xE5: case 0xE6: case 0xE7: imm = 1; break;
    case 0xE8: imm = 2; i->flow = CALL; break;
    case 0xE9: imm = 2; i->flow = JMP; break;
    case 0xEB: imm = 1; i->flow = JMP; break;
    case 0xF5: i->uses = i->defs = FC; break;
    case 0xF6: case 0xF7: case 0xFE: case 0xFF: has_m = 1; break;
    case 0xF8: case 0xF9: i->defs = FC; break;
    case 0x0F: case 0xC0: case 0xC1: case 0xC8: case 0xC9: case 0xCA: case 0xCB: case 0xCC: case 0xCD: case 0xCE:
    case 0xCF: case 0xEA: case 0xF1: case 0xF4: i->flow = OTHER; i->uses = MAIN;
        if (op == 0xCD || op == 0xF1) imm = 1;
        if (op == 0xCA || op == 0xC0 || op == 0xC8) imm = 2;
        if (op == 0xEA) imm = 4;
        break;
    }
    if (has_m) {
        u8 m = code[ip++], reg = m >> 3 & 7;
        i->m = m;
        i->disp = 0;
        if (m < 0xC0) {
            if (m >= 0x80 || (m & 0xC7) == 6) { i->disp = code[ip] | code[ip + 1] << 8; ip += 2; }
            else if (m & 0x40) i->disp = (s8)code[ip++];
        }
        if (op == 0xF6 || op == 0xF7) {
            if (reg < 2) imm = op == 0xF6 ? 1 : 2;
            if (reg != 2 && reg < 6) i->defs = reg < 4 ? ALL : FC | FO;
            if (reg > 5) i->uses = MAIN;                   /* can interrupt */
        } else if (op >= 0xFE) {
            if (reg < 2) i->defs = ALL & ~FC;
            else if (reg < 6) { i->flow = OTHER; i->uses = MAIN; }
        } else if (op == 0xD0 || op == 0xD1) {
            i->defs = reg < 4 ? FC | FO : ALL;
            if (reg == 2 || reg == 3) i->uses = FC;
        } else if (op >= 0x80 && op < 0x84 && (reg == 2 || reg == 3)) i->uses = FC;
        else if (op == 0x8E && reg == CS) { i->flow = OTHER; i->uses = MAIN; }
    }
    if (imm == 1) { i->imm = (s8)code[ip]; ip++; }
    else if (imm) { i->imm = code[ip] | code[ip + 1] << 8; ip += imm; }
    i->next = ip;
    if (i->flow == COND || i->flow == JMP || i->flow == CALL) i->target = ip + i->imm;
}

/* The flags that somebody needs from here on */
static u8 needed(u16 ip, int steps, int depth) {
    struct ins i;
    u8 need = 0, open = ALL;
    while (steps--) {
        decode(&i, ip);
        need |= i.uses & open;
        open &= ~i.defs;
        if (!open) return need;
        ip = i.next;
        if (i.flow == JMP || i.flow == CALL) ip = i.target;
        else if (i.flow == COND) {
            if (!depth) break;
            need |= needed(i.target, 4, depth - 1) & open;
        } else if (i.flow != NEXT) break;
    }
    /* Nobody waits long before asking for P and A. */
    return need | (open & MAIN);
}

/* --- Writing 68000 code ---------------------------------------------------- */
#define W(v) (*out++ = (v))
static void long_(u32 v) { W(v >> 16); W(v); }
#define AT_A5 0x2D                /* d16(A5), and the places in struct cpu */
#define AT(field) ((u16)__builtin_offsetof(struct cpu, field))
#define D(n) (n)
static const u8 reg_of[8] = { 2, 3, 4, 5, 0xFF, 0xFF, 6, 7 };   /* AX CX DX BX SP BP SI DI */
enum { BYTE_ = 1, WORD_ = 3, LONG_ = 2 };
#define MOVE(size, from, to) W((size) << 12 | ((to) & 7) << 9 | ((to) & 0x38) << 3 | (from))
/* Addressing: D(n), and with these */
#define IND(a) (0x10 | (a))
#define INC(a) (0x18 | (a))
#define DEC(a) (0x20 | (a))
#define OFF(a) (0x28 | (a))
#define IDX(a) (0x30 | (a))
#define AN(a) (0x08 | (a))
#define IMM 0x3C

static void save_flags(void) { W(0x40C0 | AT_A5); W(AT(sr)); }
static void load_flags(void) { W(0x44C0 | AT_A5); W(AT(sr)); }

/* An operand in memory: base + index + offset */
static struct { u8 base, index; s16 off; } op_;       /* index: extension word >> 8, or 0xFF */
#define USE_D0 0x08               /* D0.L */

/* Work out an address. 0 if the interpreter has to do it. */
static int operand(const struct ins *i, u8 mode) {
    static const u8 usual[8] = { DS, DS, SS, SS, DS, DS, SS, DS };
    u8 kind = i->m & 7, is_plain = (i->m & 0xC7) == 6;
    u8 seg = i->seg != 0xFF ? i->seg : is_plain ? DS : usual[kind];
    if ((seg == DS && !(mode & DS_SAFE)) || (seg == ES && !(mode & ES_SAFE))) return 0;
    if (seg == DS) op_.base = 3;
    else if (seg == SS) op_.base = 4;
    else { W(0x2240 | AT_A5); W(AT(host) + seg * 4); op_.base = 1; }
    u16 disp = i->disp;
    op_.off = disp;
    if (is_plain) {
        if (disp < 0x7FFF) { op_.index = 0xFF; return 1; }
        W(0x203C); long_(disp);                         /* move.l #,d0 */
        op_.index = USE_D0;
        op_.off = 0;
        return 1;
    }
    static const u8 single[8] = { 0, 0, 0, 0, 0x68, 0x78, 0xA8, 0x58 };   /* D6 D7 A2 D5 */
    int is_near = i->m < 0x80 && (s16)disp < 127;
    if (kind >= 4 && is_near) { op_.index = single[kind]; return 1; }
    switch (kind) {
    case 0: W(0x2005); W(0xD046); break;                /* bx + si */
    case 1: W(0x2005); W(0xD047); break;
    case 2: W(0x200A); W(0xD046); break;                /* bp + si */
    case 3: W(0x200A); W(0xD047); break;
    case 4: W(0x2006); break;
    case 5: W(0x2007); break;
    case 6: W(0x200A); break;
    case 7: W(0x2005); break;
    }
    op_.index = USE_D0;
    if (!is_near || kind < 4) {
        if (disp) { W(0x0640); W(disp); }
        op_.off = 0;
    }
    return 1;
}
/* The operand as an address, `add` bytes on. Its extension word follows with `ext`. */
static u16 ea(void) { return op_.index == 0xFF ? OFF(op_.base) : IDX(op_.base); }
static void ext(int add) { W(op_.index == 0xFF ? (u16)(op_.off + add) : op_.index << 8 | (u8)(op_.off + add)); }

static void read8(int d) { MOVE(BYTE_, ea(), D(d)); ext(0); }
static void read16(int d) {
    if (op_.index != 0xFF && op_.index >> 4 == d) {
        /* The address needs this register until the end. */
        MOVE(BYTE_, ea(), IND(5)); ext(1);
        MOVE(BYTE_, ea(), OFF(5)); ext(0); W(1);
        MOVE(WORD_, IND(5), D(d));
        return;
    }
    /* High byte by way of the scratch word: faster than a shift */
    MOVE(BYTE_, ea(), IND(5)); ext(1);
    MOVE(WORD_, IND(5), D(d));
    MOVE(BYTE_, ea(), D(d)); ext(0);
}
static void address_to_a0(void) { W(0x41C0 | ea()); ext(0); op_.base = 0; op_.index = 0xFF; op_.off = 0; }

/* Where writes have to look for translated code: done at the end of the block */
static struct { u16 *from; u16 next; } checks[MOST];
static u8 check_count;
static void check_write(u16 next) {
    MOVE(WORD_, AN(0), IND(5));
    W(0x7000);                                          /* moveq #0,d0 */
    MOVE(BYTE_, IND(5), D(0));
    W(0x4A35); W(0x0000 | AT(map));                     /* tst.b map(a5,d0.w) */
    W(0x6600);
    checks[check_count].from = out;
    checks[check_count++].next = next;
    W(0);
}
/* A0 has the address already */
static void write8(int d, u16 next) { MOVE(BYTE_, D(d), IND(0)); check_write(next); }
static void write16(int d, u16 next) {
    MOVE(BYTE_, D(d), IND(0));
    MOVE(WORD_, D(d), IND(5));
    MOVE(BYTE_, IND(5), OFF(0)); W(1);
    check_write(next);
}

/* Registers */
static int get8(int n, int temp) {                      /* gives where it is */
    if (n < 4) return n + 2;
    MOVE(WORD_, D(n - 2), IND(5));
    MOVE(BYTE_, IND(5), D(temp));
    return temp;
}
static void put8(int n, int d) {
    if (n < 4) { if (n + 2 != d) MOVE(BYTE_, D(d), D(n + 2)); return; }
    MOVE(WORD_, D(n - 2), IND(5));
    MOVE(BYTE_, D(d), IND(5));
    MOVE(WORD_, IND(5), D(n - 2));
}
static int get16(int n, int temp) {
    if (n == BP) { W(0x200A | temp << 9); return temp; }
    if (n == SP) { W(0x200E | temp << 9); W(0x908C | temp << 9); return temp; }   /* a6 - a4 */
    return reg_of[n];
}
static void put16(int n, int d) {
    if (n == BP || n == SP) {
        if (d > 1) { W(0x2000 | d); d = 0; }            /* all upper halves are 0 but D0's */
        else { W(0x0280 | d); long_(0xFFFF); }
        if (n == BP) W(0x2440 | d);
        else {
            /* SP 0 is behind the last word of the segment. */
            W(0x4A40 | d); W(0x6602); W(0x4840 | d); W(0x5240 | d); W(0x4840 | d);
            out[-4] = 0x6606;
            W(0x4DF4); W(d << 12 | 0x0800);             /* lea (a4,d.l),a6 */
        }
        return;
    }
    if (reg_of[n] != d) MOVE(WORD_, D(d), D(reg_of[n]));
}
static void push_d(int d) {
    MOVE(WORD_, D(d), IND(5));
    MOVE(BYTE_, IND(5), DEC(6));
    MOVE(BYTE_, D(d), DEC(6));
}
static void push_const(u16 v) { W(0x1D3C); W(v >> 8); W(0x1D3C); W(v & 0xFF); }
static void pop_d(int d) {                              /* not D0 */
    MOVE(BYTE_, INC(6), D(0));
    MOVE(BYTE_, INC(6), IND(5));
    MOVE(WORD_, IND(5), D(d));
    MOVE(BYTE_, D(0), D(d));
}

/* --- Ends of a block ------------------------------------------------------- */
static u32 this_where;
static u8 this_mode;
static u16 *this_code;

static void *find(u16 ip, u8 mode) {
    u32 where = (u32)cpu.s[CS] << 16 | ip;
    int h = HASH(ip);
    return blocks[h].where == where && blocks_mode[h] == mode ? blocks[h].code : 0;
}
static void go(u16 from, u16 to) {
    void *code = ((u32)cpu.s[CS] << 16 | to) == this_where ? this_code : find(to, this_mode);
    if (to <= from) {
        /* A loop: look whether there is something else to do. */
        W(0x4A2D); W(AT(stop)); W(0x6708);
        W(0x4EB9); long_((u32)leave_); W(to);
    }
    if (code) { W(0x4EF9); long_((u32)code); }
    else { W(0x4EB9); long_((u32)link_); W(to); }
}
static void by_interpreter(const struct ins *i) {
    W(0x4EB9); long_((u32)interpret_); W(i->ip); W(i->next);
}

/* D1 to DS or ES. The block goes on only if what it relies on is still so. */
static void load_segment(int n, u16 next) {
    W(0x4EB9); long_((u32)(n == DS ? load_ds_ : load_es_)); W(next);
}

/* --- Sums ------------------------------------------------------------------ */
static const u16 to_reg[8] = { 0xD000, 0x8000, 0xD100, 0x9100, 0xC000, 0x9000, 0xB100, 0xB000 };
static const u16 with_imm[8] = { 0x0600, 0x0000, 0, 0, 0x0200, 0x0400, 0x0A00, 0x0C00 };

/* Dn = Dn op Ds. size: 0 byte, 1 word */
static void sum(int op, int size, int d, int s) {
    if (op == 2 || op == 3) {
        W(0xE2ED); W(AT(sr));                           /* lsr.w sr(a5): the carry to X */
        W(0xB000 | s << 9 | s);                         /* cmp.b s,s: Z on, X stays */
        W(to_reg[op] | d << 9 | size << 6 | s);
    } else if (op == 6) W(0xB100 | s << 9 | size << 6 | d);
    else W(to_reg[op] | d << 9 | size << 6 | s);
}
static void sum_imm(int op, int size, int d, u16 v, int temp) {
    if (op == 2 || op == 3) {
        W((size ? 0x303C : 0x103C) | temp << 9); W(size ? v : v & 0xFF);
        sum(op, size, d, temp);
        return;
    }
    if (op == 0 || op == 5) {
        u16 n = size ? v : v & 0xFF;
        if (n >= 1 && n <= 8) { W((op ? 0x5100 : 0x5000) | (n & 7) << 9 | size << 6 | d); return; }
    }
    if (op == 7 && v == 0) { W(0x4A00 | size << 6 | d); return; }
    W(with_imm[op] | size << 6 | d); W(size ? v : v & 0xFF);
}

/* --- One instruction. 0: not here -------------------------------------------- */
static u8 ccr_is_valid;

/* Flags are in CCR now. `last` tells that nothing else follows for this instruction. */
static void flags_done(const struct ins *i, const struct ins *next, int is_last) {
    if (!(i->live & MAIN)) return;
    /* The next one is a jump that is the only one to ask */
    if (is_last && next && next->flow == COND && next->op < 0x80 && !(next->live & MAIN & i->defs)) {
        ccr_is_valid = 1;
        return;
    }
    save_flags();
}

static int one(const struct ins *i, const struct ins *next, u8 mode) {
    u8 op = i->op, reg = i->m >> 3 & 7, rm = i->m & 7, is_reg = i->m >= 0xC0, wide = op & 1;
    u8 live = i->live & MAIN;
    int d, s;
    if ((i->live & RARE & i->defs) || i->is_rep) return 0;
    if (op < 0x40 && (op & 7) < 6) {
        u8 n = op >> 3, kind = op & 7;
        if (kind > 3) {
            sum_imm(n, wide, 2, i->imm, 1);
            flags_done(i, next, 1);
            return 1;
        }
        /* xor ax,ax and the like */
        if (is_reg && rm == reg && wide && (n == 6 || n == 5) && reg_of[rm] != 0xFF) {
            W(0x7000 | reg_of[rm] << 9);
            flags_done(i, next, 1);
            return 1;
        }
        if (kind & 2 || is_reg) {
            /* The target is a register. */
            u8 to = kind & 2 ? reg : rm, from = kind & 2 ? rm : reg;
            if (wide && to == SP) return 0;
            if (is_reg) s = wide ? get16(from, 1) : get8(from, 1);
            else {
                if (!operand(i, mode)) return 0;
                if (wide) read16(1); else read8(1);
                s = 1;
            }
            d = wide ? get16(to, 0) : get8(to, 0);
            sum(n, wide, d, s);
            int is_direct = d > 1 || n == 7;
            flags_done(i, next, is_direct);
            if (!is_direct) { if (wide) put16(to, d); else put8(to, d); }
            return 1;
        }
        if (!operand(i, mode)) return 0;
        if (n == 7) {
            if (wide) read16(1); else read8(1);
            s = wide ? get16(reg, 0) : get8(reg, 0);
            sum(7, wide, 1, s);
            flags_done(i, next, 1);
            return 1;
        }
        address_to_a0();
        if (wide) read16(0); else read8(0);
        s = wide ? get16(reg, 1) : get8(reg, 1);
        sum(n, wide, 0, s);
        flags_done(i, next, 0);
        if (wide) write16(0, i->next); else write8(0, i->next);
        return 1;
    }
    switch (op) {
    case 0x06: case 0x0E: case 0x16: case 0x1E:
        W(0x1D2D); W(AT(s) + (op >> 3) * 2);            /* move.b s(a5),-(a6) */
        W(0x1D2D); W(AT(s) + (op >> 3) * 2 + 1);
        return 1;
    case 0x07: case 0x1F:
        pop_d(1);
        load_segment(op == 0x07 ? ES : DS, i->next);
        return 1;
    case 0x8E:
        if (reg != DS && reg != ES) return 0;
        if (is_reg) { s = get16(rm, 1); if (s != 1) MOVE(WORD_, D(s), D(1)); }
        else { if (!operand(i, mode)) return 0; read16(1); }
        load_segment(reg, i->next);
        return 1;
    case 0xC4: case 0xC5:
        if (is_reg || reg == SP || !operand(i, mode)) return 0;
        address_to_a0();
        read16(1);
        put16(reg, 1);
        op_.off = 2;
        read16(1);
        load_segment(op == 0xC4 ? ES : DS, i->next);
        return 1;
    case 0xFA: W(0x026D); W((u16)~IF); W(AT(other)); return 1;
    case 0xFB: W(0x006D); W(IF); W(AT(other)); return 1;
    case 0xFC: return !(mode & DOWNWARD);
    case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:
    case 0x48: case 0x49: case 0x4A: case 0x4B: case 0x4C: case 0x4D: case 0x4E: case 0x4F: {
        u8 n = op & 7;
        if (n == SP) return 0;
        d = get16(n, 0);
        W((op & 8 ? 0x5340 : 0x5240) | d);
        if (live & ~FC) {
            if (live & FC) {
                W(0x40C1);                              /* move sr,d1 */
                W(0x0241); W(0x000E);
                W(0x026D); W(1); W(AT(sr));             /* and.w #1,sr(a5) */
                W(0x8360 | 0x000D); out[-1] = 0x836D; W(AT(sr));    /* or.w d1,sr(a5) */
            } else flags_done(i, next, n != BP);
        }
        if (n == BP) put16(n, d);
        return 1;
    }
    case 0x54: return 0;
    case 0x50: case 0x51: case 0x52: case 0x53: case 0x55: case 0x56: case 0x57:
        push_d(get16(op & 7, 0));
        return 1;
    case 0x5C: return 0;
    case 0x58: case 0x59: case 0x5A: case 0x5B: case 0x5D: case 0x5E: case 0x5F:
        if (op == 0x5D) { pop_d(1); put16(BP, 1); } else pop_d(reg_of[op & 7]);
        return 1;
    case 0x80: case 0x82: case 0x81: case 0x83:
        if (is_reg) {
            if (wide && rm == SP) {
                if (live || (reg != 0 && reg != 5) || i->imm > 0x7FF0) return 0;
                W(0x4DEE); W(reg ? -i->imm : i->imm);   /* lea n(a6),a6 */
                return 1;
            }
            d = wide ? get16(rm, 0) : get8(rm, 0);
            sum_imm(reg, wide, d, i->imm, 1);
            int is_direct = d > 1 || reg == 7;
            flags_done(i, next, is_direct);
            if (!is_direct) { if (wide) put16(rm, d); else put8(rm, d); }
            return 1;
        }
        if (!operand(i, mode)) return 0;
        if (reg == 7) {
            if (!wide) { W(i->imm & 0xFF ? 0x0C00 | ea() : 0x4A00 | ea()); if (i->imm & 0xFF) W(i->imm & 0xFF); ext(0); }
            else { read16(1); sum_imm(7, 1, 1, i->imm, 0); }
            flags_done(i, next, 1);
            return 1;
        }
        address_to_a0();
        if (wide) read16(0); else read8(0);
        sum_imm(reg, wide, 0, i->imm, 1);
        flags_done(i, next, 0);
        if (wide) write16(0, i->next); else write8(0, i->next);
        return 1;
    case 0x84: case 0x85:
        if (is_reg) {
            s = wide ? get16(rm, 1) : get8(rm, 1);
            if (rm == reg) { W(0x4A00 | wide << 6 | s); flags_done(i, next, 1); return 1; }
        } else {
            if (!operand(i, mode)) return 0;
            if (wide) read16(1); else read8(1);
            s = 1;
        }
        d = wide ? get16(reg, 0) : get8(reg, 0);
        if (d) MOVE(WORD_, D(d), D(0));
        W(0xC000 | wide << 6 | s);
        flags_done(i, next, 1);
        return 1;
    case 0x86: case 0x87:
        if (!is_reg) {
            if (!operand(i, mode)) return 0;
            address_to_a0();
            if (wide) {
                if (reg == SP) return 0;
                read16(1);
                s = get16(reg, 0);
                MOVE(BYTE_, D(s), IND(0));
                MOVE(WORD_, D(s), IND(5));
                MOVE(BYTE_, IND(5), OFF(0)); W(1);
                put16(reg, 1);
            } else {
                read8(1);
                s = get8(reg, 0);
                MOVE(BYTE_, D(s), IND(0));
                put8(reg, 1);
            }
            check_write(i->next);
            return 1;
        }
        if (wide) {
            if (reg == SP || rm == SP) return 0;
            s = get16(rm, 1);
            if (s != 1) { MOVE(WORD_, D(s), D(1)); }
            d = get16(reg, 0);
            if (rm == BP) put16(BP, d); else put16(rm, d);
            put16(reg, 1);
            return 1;
        }
        s = get8(rm, 1);
        if (s != 1) MOVE(BYTE_, D(s), D(1));
        d = get8(reg, 0);
        put8(rm, d);
        put8(reg, 1);
        return 1;
    case 0x88: case 0x89:
        if (is_reg) {
            if (wide) put16(rm, get16(reg, 0)); else put8(rm, get8(reg, 0));
            return 1;
        }
        if (!operand(i, mode)) return 0;
        address_to_a0();
        if (wide) write16(get16(reg, 1), i->next); else write8(get8(reg, 1), i->next);
        return 1;
    case 0x8A: case 0x8B:
        if (is_reg) {
            if (wide) put16(reg, get16(rm, 0)); else put8(reg, get8(rm, 0));
            return 1;
        }
        if (!operand(i, mode)) return 0;
        if (wide) {
            if (reg_of[reg] == 0xFF) { read16(1); put16(reg, 1); }
            else read16(reg_of[reg]);
        } else if (reg < 4) read8(reg + 2);
        else { read8(1); put8(reg, 1); }
        return 1;
    case 0x8C:
        if (reg > 3) return 0;
        if (is_reg) {
            if (reg_of[rm] == 0xFF) return 0;
            W(0x302D | reg_of[rm] << 9); W(AT(s) + reg * 2);
            return 1;
        }
        if (!operand(i, mode)) return 0;
        address_to_a0();
        W(0x322D); W(AT(s) + reg * 2);
        write16(1, i->next);
        return 1;
    case 0x8D: {
        if (is_reg) return 0;
        if ((i->m & 0xC7) == 6) {
            if (reg_of[reg] == 0xFF) return 0;
            W(0x303C | reg_of[reg] << 9); W(i->disp);
            return 1;
        }
        static const u16 first[8] = { 0x2005, 0x2005, 0x200A, 0x200A, 0x2006, 0x2007, 0x200A, 0x2005 };
        W(first[rm]);
        if (rm < 4) W(rm & 1 ? 0xD047 : 0xD046);
        if (i->disp) { W(0x0640); W(i->disp); }
        put16(reg, 0);
        return 1;
    }
    case 0x8F:
        if (is_reg || !operand(i, mode)) return 0;
        address_to_a0();
        pop_d(1);
        write16(1, i->next);
        return 1;
    case 0x90: return 1;
    case 0x91: case 0x92: case 0x93: case 0x96: case 0x97:
        W(0xC540 | reg_of[op & 7]);                     /* exg d2,dn */
        return 1;
    case 0x95: W(0xC58A); return 1;                     /* exg d2,a2 */
    case 0x98: W(0x4882); return 1;
    case 0x99: W(0x4A42); W(0x5BC4); W(0x4884); return 1;
    case 0x9B: return 1;
    case 0xA0: case 0xA1: case 0xA2: case 0xA3: {
        struct ins j = *i;
        j.m = 6;
        j.disp = i->imm;
        if (!operand(&j, mode)) return 0;
        if (op == 0xA0) read8(2);
        else if (op == 0xA1) read16(2);
        else { address_to_a0(); if (wide) write16(2, i->next); else write8(2, i->next); }
        return 1;
    }
    case 0xA8: case 0xA9:
        MOVE(WORD_, D(2), D(0));
        W(0x0200 | wide << 6); W(wide ? i->imm : i->imm & 0xFF);
        flags_done(i, next, 1);
        return 1;
    case 0xA4: case 0xA5: case 0xAA: case 0xAB: case 0xAC: case 0xAD: {
        u8 from = i->seg != 0xFF ? i->seg : DS, loads = op != 0xAA && op != 0xAB, stores = op < 0xAC;
        if (mode & DOWNWARD || (stores && !(mode & ES_SAFE)) || (loads && ((from == DS && !(mode & DS_SAFE)) || (from == ES && !(mode & ES_SAFE))))) return 0;
        int data = 2;
        if (loads) {
            if (from == DS) op_.base = 3;
            else if (from == SS) op_.base = 4;
            else { W(0x2240 | AT_A5); W(AT(host) + from * 4); op_.base = 1; }
            op_.index = 0x68;
            op_.off = 0;
            data = stores ? 1 : 2;
            if (wide) read16(data); else read8(data);
            W(0x5046 | (wide ? 2 : 1) << 9);
        }
        if (stores) {
            W(0x206D); W(AT(host) + ES * 4);            /* move.l host(a5),a0 */
            W(0x41F0); W(0x7800);                       /* lea (a0,d7.l),a0 */
            W(0x5047 | (wide ? 2 : 1) << 9);
            if (wide) write16(data, i->next); else write8(data, i->next);
        }
        return 1;
    }
    case 0xB0: case 0xB1: case 0xB2: case 0xB3:
        W(0x103C | (op - 0xB0 + 2) << 9); W(i->imm & 0xFF);
        return 1;
    case 0xB4: case 0xB5: case 0xB6: case 0xB7:
        MOVE(WORD_, D(op - 0xB4 + 2), IND(5));
        W(0x1ABC); W(i->imm & 0xFF);
        MOVE(WORD_, IND(5), D(op - 0xB4 + 2));
        return 1;
    case 0xBC: W(0x7200); W(0x323C); W(i->imm); put16(SP, 1); return 1;
    case 0xBD: W(0x7000); W(0x303C); W(i->imm); W(0x2440); return 1;
    case 0xB8: case 0xB9: case 0xBA: case 0xBB: case 0xBE: case 0xBF:
        if (i->imm < 128) W(0x7000 | reg_of[op & 7] << 9 | i->imm);
        else { W(0x303C | reg_of[op & 7] << 9); W(i->imm); }
        return 1;
    case 0xC6: case 0xC7:
        if (is_reg) return 0;
        if (!operand(i, mode)) return 0;
        address_to_a0();
        if (!wide) { W(0x10BC); W(i->imm & 0xFF); }
        else { W(0x10BC); W(i->imm & 0xFF); W(0x117C); W(i->imm >> 8); W(1); }
        check_write(i->next);
        return 1;
    case 0xD0: case 0xD1: {
        /* rol ror rcl rcr shl shr - sar */
        static const u16 how[8] = { 0xE318, 0xE218, 0, 0, 0xE300, 0xE208, 0, 0xE200 };
        if (!how[reg]) return 0;
        if (reg < 2 && live & ~FC) return 0;
        if (wide && is_reg && rm == SP) return 0;
        u16 code = how[reg] | wide << 6;
        if (is_reg) d = wide ? get16(rm, 0) : get8(rm, 0);
        else {
            if (!operand(i, mode)) return 0;
            address_to_a0();
            if (wide) read16(0); else read8(0);
            d = 0;
        }
        int is_done = 0;
        if (reg == 5 && live & FO) {
            /* The overflow of SHR is the highest bit from before. */
            MOVE(WORD_, D(d), D(1));
            W(code | d);
            save_flags();
            W(0x4A01 | wide << 6); W(0x6A06);
            W(0x006D); W(2); W(AT(sr));                 /* or.w #2,sr(a5) */
            is_done = 1;
        } else W(code | d);
        if (reg < 2 && live) {
            /* Only the carry changes. */
            W(0x55C1); W(0x0241); W(1);                 /* scs d1; and.w #1,d1 */
            W(0x026D); W(0xFFFE); W(AT(sr));
            W(0x836D); W(AT(sr));
            is_done = 1;
        }
        int is_direct = is_reg && d > 1;
        if (!is_done) flags_done(i, next, is_direct);
        if (is_direct) return 1;
        if (is_reg) { if (wide) put16(rm, 0); else put8(rm, 0); }
        else if (wide) write16(0, i->next); else write8(0, i->next);
        return 1;
    }
    case 0xD2: case 0xD3: {
        static const u16 how[8] = { 0xE138, 0xE038, 0, 0, 0xE128, 0xE028, 0, 0xE020 };
        if (!is_reg || live || !how[reg] || (wide && reg_of[rm] == 0xFF)) return 0;
        W(0x7200); MOVE(BYTE_, D(3), D(1));             /* count from CL */
        if (reg >= 4) { W(0x0C41); W(32); W(0x6502); W(0x7220); }
        d = wide ? get16(rm, 0) : get8(rm, 0);
        W(how[reg] | 1 << 9 | wide << 6 | d);
        if (!wide) put8(rm, d);
        return 1;
    }
    case 0xD7:
        if (!(mode & DS_SAFE) || i->seg != 0xFF) return 0;
        W(0x7000); MOVE(BYTE_, D(2), D(0)); W(0xD045);
        MOVE(BYTE_, IDX(3), D(2)); W(0x0800);
        return 1;
    case 0xF6: case 0xF7:
        if (reg == 6 || reg == 7 || reg == 5) return 0;
        if (reg == 4 && live & (FC | FO)) return 0;
        if (reg == 1) return 0;
        if (is_reg) {
            if (wide && rm == SP) return 0;
            d = wide ? get16(rm, 0) : get8(rm, 0);
        } else {
            if (!operand(i, mode)) return 0;
            if (reg == 2 || reg == 3) address_to_a0();
            if (wide) read16(0); else read8(0);
            d = 0;
        }
        if (reg == 0) {
            if (d) MOVE(WORD_, D(d), D(0));
            W(0x0200 | wide << 6); W(wide ? i->imm : i->imm & 0xFF);
            flags_done(i, next, 1);
            return 1;
        }
        if (reg == 4) {
            if (wide) {
                if (d != 1) MOVE(WORD_, D(d), D(1));
                W(0xC2C2);                              /* mulu d2,d1 */
                MOVE(WORD_, D(1), D(2));
                W(0x4841);
                MOVE(WORD_, D(1), D(4));
            } else {
                W(0x7200); MOVE(BYTE_, D(d), D(1));
                W(0x7000); MOVE(BYTE_, D(2), D(0));
                W(0xC2C0);
                MOVE(WORD_, D(1), D(2));
            }
            return 1;
        }
        W((reg == 2 ? 0x4600 : 0x4400) | wide << 6 | d);
        if (reg == 3) flags_done(i, next, is_reg && d > 1);
        if (is_reg) { if (d < 2) { if (wide) put16(rm, 0); else put8(rm, 0); } }
        else if (wide) write16(0, i->next); else write8(0, i->next);
        return 1;
    case 0xF5: W(0x0A6D); W(1); W(AT(sr)); return 1;
    case 0xF8: W(0x026D); W(0xFFFE); W(AT(sr)); return 1;
    case 0xF9: W(0x006D); W(1); W(AT(sr)); return 1;
    case 0xFE: case 0xFF:
        if (reg < 2) {
            if (is_reg) {
                if (wide && reg_of[rm] == 0xFF) return 0;
                d = wide ? get16(rm, 0) : get8(rm, 0);
            } else {
                if (!operand(i, mode)) return 0;
                address_to_a0();
                if (wide) read16(0); else read8(0);
                d = 0;
            }
            W((reg ? 0x5300 : 0x5200) | wide << 6 | d);
            int is_direct = is_reg && d > 1;
            if (live & ~FC && live & FC) {
                W(0x40C1); W(0x0241); W(0x000E);        /* all but the carry, as for INC AX */
                W(0x026D); W(1); W(AT(sr));
                W(0x836D); W(AT(sr));
            } else if (live & ~FC) flags_done(i, next, is_direct);
            if (is_direct) return 1;
            if (is_reg) put8(rm, 0);
            else if (wide) write16(0, i->next); else write8(0, i->next);
            return 1;
        }
        if (reg == 6 && !(is_reg && rm == SP)) {
            if (is_reg) push_d(get16(rm, 0));
            else { if (!operand(i, mode)) return 0; read16(1); push_d(1); }
            return 1;
        }
        return 0;
    }
    return 0;
}

/* --- A block ---------------------------------------------------------------- */
static struct ins list[MOST + 1];

static void *translate(u16 ip, u8 mode) {
    static struct { u16 *from; u16 ip, to; } exits[MOST];
    int count = 0, exit_count = 0;
    if (out > cache + CACHE_WORDS - 1600) flush();
    /* Read */
    u16 at = ip;
    while (count < MOST) {
        struct ins *i = &list[count++];
        decode(i, at);
        at = i->next;
        if (at < i->ip) break;
        if (i->flow != NEXT && i->flow != COND) break;
    }
    u8 live;
    struct ins *last = &list[count - 1];
    if (last->flow == NEXT) live = needed(last->next, 6, 1);
    else if (last->flow == JMP || last->flow == CALL) live = needed(last->target, 6, 1);
    else live = MAIN;
    for (int n = count - 1; n >= 0; n--) {
        struct ins *i = &list[n];
        if (i->flow == COND) {
            if (n == count - 1) live = needed(i->next, 6, 1);
            live |= needed(i->target, 6, 1);
        }
        i->live = live;
        /* A shift by CL can be one by 0, which leaves all flags. */
        u8 stays = (i->op & 0xFE) == 0xD2 ? live & RARE : 0;
        live = (live & ~i->defs) | i->uses | stays;
    }
    /* Write */
    u16 *code = out;
    this_code = code;
    this_where = (u32)cpu.s[CS] << 16 | ip;
    this_mode = mode;
    check_count = 0;
    ccr_is_valid = 0;
    int is_open = 1;
    for (int n = 0; n < count; n++) {
        const struct ins *i = &list[n], *next = n + 1 < count ? i + 1 : 0;
        u16 *before = out;
        u8 checks_before = check_count, was_valid = ccr_is_valid;
        ccr_is_valid = 0;
        if (i->flow == COND && i->op < 0x80 && (i->op & 0x0E) != 0x0A) {
            static const u8 cc[16] = { 9, 8, 5, 4, 7, 6, 3, 2, 11, 10, 0, 0, 13, 12, 15, 14 };
            if (!was_valid) load_flags();
            W(0x6000 | cc[i->op & 15] << 8);
            exits[exit_count].from = out;
            exits[exit_count].ip = i->ip;
            exits[exit_count++].to = i->target;
            W(0);
        } else if (i->op == 0xE2 || i->op == 0xE3) {
            if (i->op == 0xE2) { W(0x5343); W(0x6600); }        /* subq.w #1,d3; bne */
            else { W(0x4A43); W(0x6700); }
            exits[exit_count].from = out;
            exits[exit_count].ip = i->ip;
            exits[exit_count++].to = i->target;
            W(0);
        } else if (i->flow == COND) {
            /* JP, LOOPE and LOOPNE: the interpreter jumps, and the block ends. */
            by_interpreter(i);
            go(0, i->next);
            is_open = 0;
            break;
        } else if (i->flow == JMP) { go(i->ip, i->target); is_open = 0; }
        else if (i->flow == CALL) { push_const(i->next); go(i->ip, i->target); is_open = 0; }
        else if (i->flow == RET) {
            W(0x7200);
            pop_d(1);
            if (i->op == 0xC2) { W(0x4DEE); W(i->imm); }
            W(0x4EF9); long_((u32)find_);
            is_open = 0;
        } else if (i->flow == OTHER) {
            u8 reg = i->m >> 3 & 7;
            if (i->op == 0xCB || i->op == 0xCA || i->op == 0x9A || i->op == 0xEA) {
                W(0x7200);
                if (i->op >= 0xCA && i->op <= 0xCB) {
                    pop_d(1);
                    MOVE(BYTE_, INC(6), IND(5)); out[-1] = 0x1B5E; W(1);     /* move.b (a6)+,1(a5) */
                    MOVE(BYTE_, INC(6), IND(5));
                    MOVE(WORD_, IND(5), D(0));
                    if (i->op == 0xCA) { W(0x4DEE); W(i->imm); }
                } else {
                    const u8 *c = cpu.mem + cpu.base[CS] + (u16)(i->next - 4);
                    if (i->op == 0x9A) { push_const(cpu.s[CS]); push_const(i->next); }
                    W(0x323C); W(c[0] | c[1] << 8);
                    W(0x303C); W(c[2] | c[3] << 8);
                }
                W(0x4EF9); long_((u32)far_);
            } else if (i->op == 0xFF && (reg == 3 || reg == 5) && i->m < 0xC0 && operand(i, mode)) {
                address_to_a0();
                W(0x7200);
                read16(1);
                op_.off = 2;
                read16(0);
                if (reg == 3) { push_const(cpu.s[CS]); push_const(i->next); }
                W(0x4EF9); long_((u32)far_);
            } else if (i->op == 0xFF && (reg == 2 || reg == 4) && !(i->m >= 0xC0 && (i->m & 7) == SP) && (i->m >= 0xC0 || operand(i, mode))) {
                /* CALL and JMP to what a register or the memory has */
                W(0x7200);
                if (i->m >= 0xC0) { int d = get16(i->m & 7, 1); if (d != 1) MOVE(WORD_, D(d), D(1)); }
                else read16(1);
                if (reg == 2) push_const(i->next);
                W(0x4EF9); long_((u32)find_);
            } else {
                out = before;
                by_interpreter(i);
                W(0x4EB9); long_((u32)leave_); W(i->next);
            }
            is_open = 0;
        } else if (!one(i, next, mode)) {
            out = before;
            check_count = checks_before;
            ccr_is_valid = 0;
            by_interpreter(i);
        }
    }
    if (is_open) go(last->ip, last->next);
    for (int n = 0; n < exit_count; n++) {
        *exits[n].from = (u8 *)out - (u8 *)exits[n].from;
        go(exits[n].ip, exits[n].to);
    }
    for (int n = 0; n < check_count; n++) {
        *checks[n].from = (u8 *)out - (u8 *)checks[n].from;
        W(0x3B7C); W(checks[n].next); W(AT(ip));        /* move.w #,ip(a5) */
        W(0x4EB9); long_((u32)written_);
        W(0x6000);
        u16 back = (u8 *)(checks[n].from + 1) - (u8 *)out;
        W(back);
    }
    /* Remember what was translated. */
    u32 a = cpu.base[CS] + ip, end = cpu.base[CS] + last->next;
    if (end <= a) end = a + 1;
    for (u32 p = a & ~3u; p < end; p += 4) code_bits[p >> 5] |= 1 << (p >> 2 & 7);
    for (u32 p = a >> 8; p <= (end - 1) >> 8; p++) cpu.map[(p + ((0x1000000u - MEM_SIZE) >> 8)) & 255] = 1;
    int h = HASH(ip);
    forget(h);
    while (out < code + 4) W(0x4E71);
    parts[h].from = a;
    parts[h].size = end - a;
    blocks[h].where = this_where;
    blocks[h].code = code;
    blocks_mode[h] = mode;
    translated++;
    return code;
}

/* --- Running ------------------------------------------------------------------ */
static void flags_to_c(void) {
    u16 sr = cpu.sr, p = cpu.fixed;
    if (!cpu.forced) { u8 v = cpu.res; v ^= v >> 4; p = 0x6996 >> (v & 15) & 1 ? 0 : PF; }
    cpu.carry = sr & 1;
    cpu.over = sr & 2 ? -1 : 0;
    cpu.fixed = (sr & 4 ? ZF : 0) | (sr & 8 ? SF : 0) | (p & PF);      /* P is that of the interpreter */
    cpu.forced = 1;
}
static void flags_from_c(void) {
    u16 f = 0;
    if (cpu.carry) f |= 1;
    if (cpu.over < 0) f |= 2;
    if (cpu.forced) { if (cpu.fixed & ZF) f |= 4; if (cpu.fixed & SF) f |= 8; }
    else { if (cpu.res == 0) f |= 4; else if (cpu.res < 0) f |= 8; }
    cpu.sr = f;
}

/* For translated code: one instruction by the interpreter. Not 0: do not go on there.
 */
int interpret_one(void) {
    interpreted++;
    u8 mode = cpu.mode;
    cpu.flushed = 0;
    flags_to_c();
    cpu_run(1);
    flags_from_c();
    return cpu.ip != cpu.expected || cpu.flushed || cpu.halted || mode_now() != mode;
}

extern u8 idle;
void translate_run(int is_short) {
    static u8 is_started;
    if (!is_started) { is_started = 1; flush(); }
    int turns = is_short ? 8 : 10000;
    cpu.patch = 0;
    while (!cpu.stop && !cpu.halted && !idle && turns--) {
        u8 mode = cpu.mode = mode_now();
        if (cpu.base[CS] >= MEM_SIZE || cpu.base[SS] >= MEM_SIZE || cpu.other & TF) {
            cpu.patch = 0;
            cpu_run_to_jump();
            continue;
        }
        void *code = find(cpu.ip, mode);
        if (!code) {
            u16 v = (cpu.ip ^ cpu.s[CS]) & 1023;
            if (++visits[v] < often) {
                cpu.patch = 0;
                cpu_run_to_jump();
                continue;
            }
            visits[v] = 0;
            u32 patch = cpu.patch;
            u32 before = flushes;
            code = translate(cpu.ip, mode);
            cpu.patch = flushes != before ? 0 : patch;
        }
        if (cpu.patch) {
            u16 *p = (u16 *)cpu.patch;
            p[0] = 0x4EF9;
            p[1] = (u32)code >> 16;
            p[2] = (u32)code;
            cpu.patch = 0;
        }
        flags_from_c();
        enter(code);
        flags_to_c();
        if (cpu.flushed == 2) { cpu.flushed = 0; code_written(written_at); }
    }
}
#else
void code_changed(u32 a, u32 n) { (void)a; (void)n; }
#endif
