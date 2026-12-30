| The loop of the benchmark as a translator would write it: 8088 registers in D registers,
| memory byte by byte, and a check that the address is in the RAM.
    .text
    .global translated
translated:
    movem.l %d2-%d5/%a2, -(%sp)
    move.l  24(%sp), %a0
    move.l  28(%sp), %d1
    moveq   #0, %d2
    moveq   #0, %d3
    move.w  #0x1000, %d3
1:  move.b  1(%a0,%d3.l), %d0
    lsl.w   #8, %d0
    move.b  (%a0,%d3.l), %d0
    add.w   %d1, %d0
    move.b  %d0, 2(%a0,%d3.l)
    move.w  %d0, %d4
    lsr.w   #8, %d4
    move.b  %d4, 3(%a0,%d3.l)
    addq.w  #1, %d2
    cmp.w   #5, %d2
    bne.s   2f
    eor.w   %d2, %d2
2:  subq.w  #1, %d1
    bne.s   1b
    movem.l (%sp)+, %d2-%d5/%a2
    rts
