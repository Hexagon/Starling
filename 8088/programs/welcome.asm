; What the PC says after the start
        cpu 8086
        org 0x100
        mov ax, 1
        int 0x10
        mov dx, text
        mov ah, 9
        int 0x21
        ret
text:   db "Starling PC", 13, 10
        db "MS-DOS 2.0 on an 8088 in a Starling-16", 13, 10, 13, 10
        db "Try DIR, SNAKE, COLORS, PRIMES, HELLO", 13, 10
        db "MODE80 and MODE40 change the width", 13, 10, "$"
