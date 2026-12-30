; Snake for the text screen with 40 columns. Arrows or WASD, Esc ends.
        cpu 8086
        org 0x100
        mov ax, 1
        int 0x10
        mov ah, 1
        mov cx, 0x2000          ; no cursor
        int 0x10
        cld
        mov ax, 0xB800
        mov es, ax
        xor ah, ah
        int 0x1A
        mov [seed], dx
; A frame
        mov ax, 0x1BB0
        xor di, di
        mov cx, 40
        rep stosw
        mov di, 24 * 80
        mov cx, 40
        rep stosw
        mov di, 80
        mov cx, 23
.side:  stosw
        add di, 76
        stosw
        loop .side
        mov word [way], 2
        mov word [length], 4
        mov word [head], 0
        mov di, 12 * 80 + 40
        mov [where], di
        call food
main:   call wait_tick
        mov ah, 1
        int 0x16
        jz move
        xor ah, ah
        int 0x16
        cmp al, 27
        je leave_
        or al, 32
        mov bx, -80
        cmp al, 'w'
        je turn
        cmp ah, 0x48
        je turn
        mov bx, 80
        cmp al, 's'
        je turn
        cmp ah, 0x50
        je turn
        mov bx, -2
        cmp al, 'a'
        je turn
        cmp ah, 0x4B
        je turn
        mov bx, 2
        cmp al, 'd'
        je turn
        cmp ah, 0x4D
        jne move
turn:   mov ax, bx
        add ax, [way]
        jz move                 ; not back
        mov [way], bx
move:   mov di, [where]
        add di, [way]
        mov al, [es:di]
        cmp al, 4
        je eat
        cmp al, ' '
        jne over
        jmp short step
eat:    inc word [length]
        push di
        call food
        mov dx, 2
        call tone
        pop di
step:   mov [where], di
        mov word [es:di], 0x0ADB
        mov bx, [head]
        mov [body + bx], di
        mov ax, [length]          ; the end of the tail
        add ax, ax
        sub bx, ax
        and bx, 1023
        mov si, [filled]
        cmp si, [length]
        jb .grow
        mov di, [body + bx]
        mov word [es:di], 0x0720
        jmp short .on
.grow:  inc word [filled]
.on:    add word [head], 2
        and word [head], 1023
        jmp main
over:   mov dx, 5
        call tone
        mov ah, 2
        mov bh, 0
        mov dx, 0x0A0F
        int 0x10
        mov dx, text
        mov ah, 9
        int 0x21
        mov cx, 20
.pause: call wait_tick
        loop .pause
        xor ah, ah
        int 0x16
leave_: mov ax, 1
        int 0x10
        ret

wait_tick:
        push cx
        mov bp, 2
.tick:  xor ah, ah
        int 0x1A
        mov si, dx
.same:  hlt
        xor ah, ah
        int 0x1A
        cmp si, dx
        je .same
        dec bp
        jnz .tick
        pop cx
        ret

food:   mov ax, [seed]
        mov bx, 25173
        mul bx
        add ax, 13849
        mov [seed], ax
        and ax, 0x7FE
        cmp ax, 24 * 80
        jae food
        mov di, ax
        cmp byte [es:di], ' '
        jne food
        mov word [es:di], 0x0C04
        ret

tone:   mov al, 0xB6            ; DX ticks
        out 0x43, al
        mov ax, 1500
        out 0x42, al
        mov al, ah
        out 0x42, al
        in al, 0x61
        or al, 3
        out 0x61, al
        mov cx, dx
.wait:  hlt
        loop .wait
        in al, 0x61
        and al, 0xFC
        out 0x61, al
        ret

text:   db "GAME OVER$"
seed:   dw 1
way:    dw 2
length:   dw 4
head:   dw 0
filled: dw 0
where:  dw 0
body:   times 512 dw 0
