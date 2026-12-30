OUTPUT_ARCH(m68k)
MEMORY
{
  rom (rx) : ORIGIN = 0x000000, LENGTH = 0x400000
  ram (rw) : ORIGIN = 0xFC0000, LENGTH = 0x3F800     /* the rest is the stack */
}
SECTIONS
{
  .text : { KEEP(*(.vectors)) *(.text .text.*) *(.rodata .rodata.*) . = ALIGN(4); } > rom
  .guest (NOLOAD) : { *(.guest) } > ram              /* at the beginning, on 64 KB */
  .data : { . = ALIGN(4); data_start = .; *(.data .data.*) . = ALIGN(4); data_end = .; } > ram AT > rom
  .bss (NOLOAD) : { *(.bss .bss.* COMMON) . = ALIGN(4); } > ram
  data_from = LOADADDR(.data);
  data_words = (data_end - data_start) / 2;
  .disk ALIGN(LOADADDR(.data) + SIZEOF(.data), 512) : { *(.disk) } > rom
  /DISCARD/ : { *(.comment) *(.eh_frame) *(.note*) }
}
