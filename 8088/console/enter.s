| Between C and translated code: see src/translate.c. The numbers are places in struct cpu.
    .text
    .equ SR_, 2
    .equ STOP, 4
    .equ MODE, 5
    .equ EXPECTED, 6
    .equ PATCH, 8
    .equ FLUSHED, 12
    .equ REGS, 16
    .equ SEGS, 32
    .equ IP, 40
    .equ HOST, 44
    .equ BLOCKS, 512

| A6 from SP. SP 0 is behind the last word.
    .macro load_registers
    moveq   #0, %d2
    move.l  %d2, %d3
    move.l  %d2, %d4
    move.l  %d2, %d5
    move.l  %d2, %d6
    move.l  %d2, %d7
    move.w  REGS(%a5), %d2
    move.w  REGS+2(%a5), %d3
    move.w  REGS+4(%a5), %d4
    move.w  REGS+6(%a5), %d5
    move.w  REGS+12(%a5), %d6
    move.w  REGS+14(%a5), %d7
    movem.l HOST+8(%a5), %a3-%a4        | SS, DS
    exg     %a3, %a4
    moveq   #0, %d1
    move.w  REGS+10(%a5), %d1
    move.l  %d1, %a2
    moveq   #0, %d1
    subq.w  #1, REGS+8(%a5)
    move.w  REGS+8(%a5), %d1
    addq.w  #1, REGS+8(%a5)
    lea     1(%a4,%d1.l), %a6
    .endm

    .macro save_registers
    move.w  %d2, REGS(%a5)
    move.w  %d3, REGS+2(%a5)
    move.w  %d4, REGS+4(%a5)
    move.w  %d5, REGS+6(%a5)
    move.w  %d6, REGS+12(%a5)
    move.w  %d7, REGS+14(%a5)
    move.w  %a2, REGS+10(%a5)
    move.l  %a6, %d2
    sub.l   %a4, %d2
    move.w  %d2, REGS+8(%a5)
    .endm

| void enter(void *code)
    .global enter
enter:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  48(%sp), %a0
    lea     cpu, %a5
    load_registers
    jmp     (%a0)

leave:
    save_registers
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

| The next block is not known. The address of the 8088 is behind the call.
    .global link_
link_:
    move.l  (%sp)+, %a0
    move.w  (%a0), IP(%a5)
    subq.l  #6, %a0
    move.l  %a0, PATCH(%a5)
    bra     leave

    .global leave_
leave_:
    move.l  (%sp)+, %a0
    move.w  (%a0), IP(%a5)
    clr.l   PATCH(%a5)
    bra     leave

| Go to the address in D1, whose upper half is 0.
    .global find_
find_:
    tst.b   STOP(%a5)
    bne.s   1f
    move.w  %d1, %d0
    lsr.w   #8, %d0
    lsr.w   #1, %d0
    eor.w   %d1, %d0
    and.w   #BLOCKS-1, %d0
    lea     blocks_mode, %a1
    move.b  (%a1,%d0.w), (%a5)
    move.b  MODE(%a5), 1(%a5)
    lsl.w   #3, %d0
    lea     blocks, %a0
    lea     (%a0,%d0.w), %a0
    move.w  (%a5), %d0
    ror.w   #8, %d0
    cmp.w   (%a5), %d0              | both bytes are the same
    bne.s   1f
    move.w  SEGS+2(%a5), %d0
    cmp.w   (%a0)+, %d0
    bne.s   1f
    cmp.w   (%a0)+, %d1
    bne.s   1f
    move.l  (%a0), %a0
    jmp     (%a0)
1:  move.w  %d1, IP(%a5)
    clr.l   PATCH(%a5)
    bra     leave

| A write came near translated code. A0 is where. IP is that of the next instruction.
    .global written_
written_:
    move.l  %a0, %d0
    sub.l   #memory, %d0
    cmp.l   #0x30000, %d0
    bcc.s   2f
    move.l  %d0, %d1
    lsr.l   #5, %d0
    lsr.w   #2, %d1
    lea     code_bits, %a1
    btst    %d1, (%a1,%d0.l)
    bne.s   1f
    move.l  %a0, %d0
    addq.l  #1, %d0
    sub.l   #memory, %d0
    move.l  %d0, %d1
    lsr.l   #5, %d0
    lsr.w   #2, %d1
    btst    %d1, (%a1,%d0.l)
    bne.s   1f
2:  rts
1:  addq.l  #4, %sp
    move.l  %a0, %d0
    sub.l   #memory, %d0
    move.l  %d0, written_at
    move.b  #2, FLUSHED(%a5)
    clr.l   PATCH(%a5)
    bra     leave

| An instruction for the interpreter: its address and the next one are behind the call.
    .global interpret_
interpret_:
    move.l  (%sp)+, %a0
    move.w  (%a0)+, IP(%a5)
    move.w  (%a0)+, EXPECTED(%a5)
    move.l  %a0, -(%sp)
    save_registers
    jbsr    interpret_one
    move.l  (%sp)+, %a0
    lea     cpu, %a5
    tst.l   %d0
    bne.s   1f
    load_registers
    jmp     (%a0)
1:  clr.l   PATCH(%a5)
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

| Value in D1. Behind the call is the next address of the 8088.
    .macro load_segment number, safe
    move.w  %d1, SEGS+\number*2(%a5)
    moveq   #0, %d0
    move.w  %d1, %d0
    lsl.l   #4, %d0
    move.l  %d0, BASE+\number*4(%a5)
    .if \number == 3
    move.l  %d0, DS_(%a5)
    .endif
    cmp.l   #0x30000, %d0
    scs     %d1
    and.b   #\safe, %d1
    add.l   #memory, %d0
    move.l  %d0, HOST+\number*4(%a5)
    .if \number == 3
    move.l  %d0, %a3
    .endif
    move.b  MODE(%a5), %d0
    and.b   #\safe, %d0
    move.l  (%sp)+, %a0
    cmp.b   %d0, %d1
    bne.s   1f
    jmp     2(%a0)
1:  move.w  (%a0), IP(%a5)
    clr.l   PATCH(%a5)
    bra     leave
    .endm
    .equ BASE, 330
    .equ DS_, 346

    .global load_ds_, load_es_
load_ds_:
    load_segment 3, 1
load_es_:
    load_segment 0, 2

| Go to D0:D1.
    .global far_
far_:
    move.w  %d0, SEGS+2(%a5)
    move.w  %d0, (%a5)
    moveq   #0, %d0
    move.w  (%a5), %d0
    lsl.l   #4, %d0
    move.l  %d0, BASE+4(%a5)
    cmp.l   #0x30000, %d0
    bcc.s   1f
    add.l   #memory, %d0
    move.l  %d0, HOST+4(%a5)
    jmp     find_
1:  add.l   #memory, %d0
    move.l  %d0, HOST+4(%a5)
    move.w  %d1, IP(%a5)
    clr.l   PATCH(%a5)
    jmp     leave
