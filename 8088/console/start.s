| The beginning of the ROM: vectors, and what C cannot do itself
    .section .vectors, "a"
    .long   0x1000000 - 4
    .long   start
    .rept   24
    .long   fault
    .endr
    .long   ignore, ignore, ignore, ignore, vblank, ignore      | level 2 to 7
    .rept   32
    .long   fault
    .endr
    .ascii  "STARLING"
    .space  8
    .ascii  "Starling PC"
    .space  37

    .text
    .global start
start:
    move.w  #0x2700, %sr
    lea     0xFC0000, %a0
    move.l  #0x40000 / 4 - 1, %d0
    moveq   #0, %d1
1:  move.l  %d1, (%a0)+
    subq.l  #1, %d0
    bpl.s   1b
    lea     data_from, %a0
    lea     data_start, %a1
    move.l  #data_words, %d0
    bra.s   3f
2:  move.w  (%a0)+, (%a1)+
3:  subq.l  #1, %d0
    bpl.s   2b
    jbsr    main

ignore:
    rte

| Another picture begins: leave the 8088 for a moment
vblank:
    tst.w   0x800000
    addq.w  #1, fields
    st      stop
    rte

| Something is wrong with the emulator: red screen
fault:
    move.w  #0x2700, %sr
    move.b  #0, 0x800045
    move.b  #0, 0x800047
    move.b  #0x38, 0x800049
    move.b  #0, 0x80004B
1:  bra.s   1b

| The 68000 multiplies 16 bits.
    .global __mulsi3
__mulsi3:
    move.w  4(%sp), %d0
    mulu.w  10(%sp), %d0
    move.w  6(%sp), %d1
    mulu.w  8(%sp), %d1
    add.w   %d1, %d0
    swap    %d0
    clr.w   %d0
    move.w  6(%sp), %d1
    mulu.w  10(%sp), %d1
    add.l   %d1, %d0
    rts
