; Counts the primes below 8192 some times, and tells how long it took
        cpu 8086
        org 0x100
SIZE    equ 8192
ROUNDS  equ 10
        mov dx, text
        mov ah, 9
        int 0x21
        xor ah, ah
        int 0x1A
        mov [begin], dx
        mov word [round], ROUNDS
again:  mov di, flags
        mov cx, SIZE / 2
        mov ax, 0x0101
        rep stosw
        xor bp, bp              ; how many
        mov si, 2
next:   cmp byte [flags + si], 0
        je no
        inc bp
        mov bx, si
        add bx, si
cross:  cmp bx, SIZE
        jae no
        mov byte [flags + bx], 0
        add bx, si
        jmp short cross
no:     inc si
        cmp si, SIZE
        jb next
        dec word [round]
        jnz again
        mov ax, bp
        call number
        mov dx, text2
        mov ah, 9
        int 0x21
        xor ah, ah
        int 0x1A
        mov ax, dx
        sub ax, [begin]
        call number
        mov dx, text3
        mov ah, 9
        int 0x21
        ret
number: mov bx, 10
        xor cx, cx
.more:  xor dx, dx
        div bx
        push dx
        inc cx
        or ax, ax
        jnz .more
.show:  pop dx
        add dl, '0'
        mov ah, 2
        int 0x21
        loop .show
        ret
text:   db "Primes below 8192, 10 times...", 13, 10, "$"
text2:  db " primes, ", "$"
text3:  db " ticks (18.2 are a second)", 13, 10, "$"
begin:  dw 0
round:  dw 0
flags:
