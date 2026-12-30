/* An 8088 for the Starling-16. The same code runs on a PC for the tests. */
#ifndef CPU_H
#define CPU_H
typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef signed short s16;
typedef unsigned int u32;
typedef signed int s32;

enum { AX, CX, DX, BX, SP, BP, SI, DI };
enum { ES, CS, SS, DS };
enum { CF = 1, PF = 4, AF = 16, ZF = 64, SF = 128, TF = 256, IF = 512, DF = 1024, OF = 2048 };

#ifndef MEM_SIZE
#define MEM_SIZE 0x20000u
#endif

struct cpu {
    u16 r[8];
    u16 s[4];
    u16 ip;
    u16 halted;
    /* Flags, kept as what they are made of */
    s16 res;      /* zero, sign and parity; a byte is extended */
    u16 carry;    /* 0 or not */
    u16 aux;      /* bit 4 */
    s16 over;     /* bit 15 */
    u16 other;    /* TF, IF and DF */
    u16 forced;   /* after POPF: SF, ZF and PF can be what no result gives */
    u16 fixed;
    u32 base[4];
    u32 ds, ss;   /* where data and stack are: with a prefix, something else */
    u8 *mem;
};
extern struct cpu cpu;

void cpu_reset(u8 *mem);
void cpu_run(u32 count);          /* that many instructions, or until HLT */
void cpu_interrupt(int n);
void cpu_segment(int n, u16 value);
u16 cpu_flags(void);
void cpu_set_flags(u16 flags);

/* The machine around it */
u8 port_in(u16 port);
void port_out(u16 port, u8 value);
u8 far_read(u32 address);         /* above MEM_SIZE */
void far_write(u32 address, u8 value);
void bios(int n);                 /* the instruction F1 n, for a BIOS in C */
#endif
