; MODE80: 80 letters in a line. The console shows the 64 around the cursor.
        cpu 8086
        org 0x100
        mov ax, 3
        int 0x10
        ret
