OUTPUT_ARCH(m68k)
MEMORY
{
  rom (rx) : ORIGIN = 0x000000, LENGTH = 0x400000
  /* The RAM of the 8088 is the last, since the ROM follows after the last address:
     what goes past its end does no harm. */
  ram (rw) : ORIGIN = 0xFC0000, LENGTH = 0x40000 - 0x30000
}
SECTIONS
{
  .text : { KEEP(*(.vectors)) *(.text .text.*) *(.rodata .rodata.*) . = ALIGN(4); } > rom
  .data : { . = ALIGN(4); data_start = .; *(.data .data.*) . = ALIGN(4); data_end = .; } > ram AT > rom
  .bss (NOLOAD) : { *(.bss .bss.* COMMON) . = ALIGN(4); . += 0x700; stack_end = .; } > ram
  memory = 0x1000000 - 0x30000;
  data_from = LOADADDR(.data);
  data_words = (data_end - data_start) / 2;
  .disk ALIGN(LOADADDR(.data) + SIZEOF(.data), 512) : { *(.disk) } > rom
  /DISCARD/ : { *(.comment) *(.eh_frame) *(.note*) }
}
