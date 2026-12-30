; The smallest program for DOS
        cpu 8086
        org 0x100
        mov dx, text
        mov ah, 9
        int 0x21
        ret
text:   db "Hello from an 8088 inside a console that never existed!", 13, 10, "$"
