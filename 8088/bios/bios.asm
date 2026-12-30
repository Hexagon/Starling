; The part of the BIOS that programs see at F000:E000. The work is done in src/pc.c:
; the instruction F1 n, which no real 8088 has, calls it.
        cpu 8086
        org 0xE000
%macro service 1
int_%1: db 0xF1, 0x%1
        iret
%endmacro
        service 10
        service 11
        service 12
        service 13
        service 14
        service 15
        service 17
        service 18
        service 1A
; Waits for a key with interrupts on
int_16: sti
        db 0xF1, 0x16
        iret
; Timer: counts, and calls the program that wants to know
int_08: db 0xF1, 0x08
        int 0x1C
        iret
int_09: db 0xF1, 0x09
        iret
int_19: db 0xF1, 0x19           ; loads the first sector, and goes on there
        iret
nothing: iret
; Division by zero
int_00: db 0xF1, 0x00
        iret

disk_table: db 0xCF, 0x02, 0x25, 2, 9, 0x2A, 0xFF, 0x50, 0xF6, 0x0F, 0x08

; What the vectors 00 to 1F are
        align 2
vectors:
        dw int_00, nothing, nothing, nothing, nothing, nothing, nothing, nothing
        dw int_08, int_09, nothing, nothing, nothing, nothing, nothing, nothing
        dw int_10, int_11, int_12, int_13, int_14, int_15, int_16, int_17
        dw int_18, int_19, int_1A, nothing, nothing, nothing, disk_table, 0
        times 0x100 - ($ - $$) db 0

        times 0x1FF0 - ($ - $$) db 0xFF
        jmp 0xF000:int_19
        db "12/30/26"
        db 0xFF, 0xFE, 0xFF     ; a PC/XT
