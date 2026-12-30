; Writes to the memory of the screen: all colors
        cpu 8086
        org 0x100
        mov ax, 1
        int 0x10
        mov ax, 0xB800
        mov es, ax
        xor bx, bx              ; color
        mov dx, 16
        mov di, 80 * 3 + 8
row:    push di
        mov cx, 8
        mov ah, bl
cell:   mov al, 'A'
        stosw
        mov al, 1
        stosw
        mov al, 0xDB
        stosw
        mov al, 'z'
        stosw
        add ah, 16
        and ah, 0x7F
        loop cell
        pop di
        add di, 80
        inc bl
        dec dx
        jnz row
        mov ah, 2
        mov dx, 0x1500
        xor bh, bh
        int 0x10
        ret
