/* The PC around the 8088 */
#ifndef PC_H
#define PC_H
#include "cpu.h"

extern u8 memory[MEM_SIZE];
extern u8 screen[4096];           /* text at B8000: letter and colors */
extern u32 dirty;                 /* rows that changed, a bit for each; bit 31: all */
extern u8 columns;                /* 40 or 80 */
extern u8 idle;                   /* the program waits for a key */
extern u16 beep;                  /* counter of the timer chip, or 0 */

void pc_start(const u8 *disk, u32 size);
void pc_frame(void);              /* 60 times a second */
int pc_slice(void);
void pc_run(void);                /* until `stop` */
void pc_key(u8 scan);             /* a scan code from the keyboard */
int cursor_place(void);           /* column + row * 256, or -1 */

/* For the translator: this memory was written. */
void code_changed(u32 address, u32 size);
void translate_run(int is_short); /* until cpu.stop, or sooner */
#endif
