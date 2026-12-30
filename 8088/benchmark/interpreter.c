#include "starling.h"
#include "cpu.h"
/* mov cx,0 / mov si,1000 / l: mov ax,[si] / add ax,cx / mov [si+2],ax / inc bx / cmp bx,5 / jne l2 / xor bx,bx / l2: loop l / jmp start */
static const u8 code[26] = {0xB9,0,0, 0xBE,0,0x10, 0x8B,4, 1,0xC8, 0x89,0x44,2, 0x43, 0x83,0xFB,5, 0x75,2, 0x31,0xDB, 0xE2,0xEF, 0xEB,0xE7};
static u8 mem[MEM_SIZE];
static int n;
u8 port_in(u16 p){(void)p;return 0;} void port_out(u16 p,u8 v){(void)p;(void)v;}
u8 far_read(u32 a){(void)a;return 0xFF;} void far_write(u32 a,u8 v){(void)a;(void)v;} void bios(int k){(void)k;}
void init(void){ register struct cpu *c __asm__("a5") = &cpu; __asm__ volatile(""::"a"(c)); for(unsigned i=0;i<sizeof code;i++) mem[0x7C00+i]=code[i]; cpu_reset(mem); cpu.ip=0x7C00; cls(1); }
void update(void){ cpu_run(5000); n++; if(n==20) rectfill(248,0,8,8,8); if(n==120) rectfill(248,0,8,8,9); }
