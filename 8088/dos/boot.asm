; First sector of the disk: loads IO.SYS and MSDOS.SYS, which are the first files and lie
; behind each other, to 0070:0000. tools/disk.py puts in how many sectors they have.
        cpu 8086
        org 0x7C00
        jmp short start
        nop
        db "STARLING"
bytes:  dw 512
        db 2                    ; sectors for a cluster
        dw 1                    ; this sector
        db 2                    ; tables
        dw 112                  ; files in the main directory
        dw 720                  ; sectors
        db 0xFD
        dw 2                    ; sectors for a table
track:  dw 9
sides:  dw 2
        dw 0
count:  dw 0                    ; from here on: filled in by disk.py
first:  dw 0
start:  cli
        xor ax, ax
        mov ss, ax
        mov sp, 0x7C00
        mov ds, ax
        sti
        cld
        mov ax, 0x70
        mov es, ax
next:   mov ax, [first]
        xor dx, dx
        div word [track]
        inc dx
        mov cl, dl
        xor dx, dx
        div word [sides]
        mov ch, al
        mov dh, dl
        xor dl, dl
        xor bx, bx
        mov ax, 0x0201
        int 0x13
        jc bad
        mov ax, es
        add ax, 32
        mov es, ax
        inc word [first]
        dec word [count]
        jnz next
        jmp 0x70:0
bad:    mov si, text
again:  lodsb
        or al, al
        jz $
        mov ah, 14
        int 0x10
        jmp again
text:   db "Disk error", 0
        times 510 - ($ - $$) db 0
        dw 0xAA55
