; IO.SYS: the devices of MS-DOS 2.0 for this PC, all by means of the BIOS. SYSINIT, which
; Microsoft gave to makers of computers as an object file, is linked behind it by
; tools/disk.py. That fills in the table at the beginning.
        cpu 8086
        org 0
        jmp init
        nop
p_reinit:   dw re_init
p_resident: dw resident_end
sysinit:    dw 0, 0             ; far address of SYSINIT
p_current:  dw 0                ; offsets of its variables
p_final:    dw 0
p_devices:  dw 0
p_memory:   dw 0
dos_at:     dw 0                ; segment where MSDOS.SYS was loaded

; --- Devices ---------------------------------------------------------------
%macro device 5                 ; name, next, attributes, table, 8 letters
%1:     dw %2
%ifidn %2, -1
        dw -1
%else
        dw 0x70
%endif
        dw %3, strategy, %1_int
        db %5
%1_int: push si
        mov si, %4
        jmp entry
%endmacro

        device con_dev, aux_dev, 0x8003, con_table, "CON     "
        device aux_dev, prn_dev, 0x8000, aux_table, "AUX     "
        device prn_dev, clock_dev, 0x8000, prn_table, "PRN     "
        device clock_dev, disk_dev, 0x8008, clock_table, "CLOCK$  "
disk_dev: dw -1, -1
        dw 0x0000, strategy, disk_int
        db 1, 0, 0, 0, 0, 0, 0, 0
disk_int: push si
        mov si, disk_table
        jmp entry

con_table:   dw done, done, done, done, con_read, con_peek, done, con_flush, con_write, con_write, done, done, done
aux_table:   dw done, done, done, done, aux_read, busy, busy, done, done, done, done, done, done
prn_table:   dw done, done, done, done, done, busy, busy, done, prn_write, prn_write, done, done, done
clock_table: dw done, done, done, done, clock_read, busy, done, done, clock_write, clock_write, done, done, done
disk_table:  dw disk_init, disk_check, disk_bpb, done, disk_read, busy, done, done, disk_write, disk_write, done, done, done

request: dw 0, 0
strategy:
        mov [cs:request], bx
        mov [cs:request + 2], es
        retf

entry:  push ax
        push bx
        push cx
        push dx
        push di
        push bp
        push ds
        push es
        cld
        lds bx, [cs:request]
        mov al, [bx + 2]
        cmp al, 12
        ja unknown
        cbw
        add si, ax
        add si, ax
        mov cx, [bx + 18]
        les di, [bx + 14]
        jmp [cs:si]

unknown: mov ax, 0x8103
        jmp short leave_
busy:   mov ax, 0x0300
        jmp short leave_
done:   mov ax, 0x0100
leave_: lds bx, [cs:request]
        mov [bx + 3], ax
        pop es
        pop ds
        pop bp
        pop di
        pop dx
        pop cx
        pop bx
        pop ax
        pop si
        retf

; --- Screen and keyboard ---
ahead:  db 0                    ; scan code after a 0

con_read:
        jcxz .end
.next:  xor ax, ax
        xchg al, [cs:ahead]
        or al, al
        jnz .have
        int 0x16
        or ax, ax
        jz .next
        or al, al
        jnz .have
        mov [cs:ahead], ah
.have:  stosb
        loop .next
.end:   jmp done

con_peek:
        mov al, [cs:ahead]
        or al, al
        jnz .have
        mov ah, 1
        int 0x16
        jz .none
.have:  lds bx, [cs:request]
        mov [bx + 13], al
        jmp done
.none:  jmp busy

con_flush:
        mov byte [cs:ahead], 0
.next:  mov ah, 1
        int 0x16
        jz .end
        xor ax, ax
        int 0x16
        jmp .next
.end:   jmp done

con_write:
        jcxz .end
.next:  mov al, [es:di]
        inc di
        mov ah, 0xF0            ; like 0E, with ANSI codes
        int 0x10
        loop .next
.end:   jmp done

aux_read:
        mov al, 26
        rep stosb
        jmp done

prn_write:
        jcxz .end
.next:  mov al, [es:di]
        inc di
        xor dx, dx
        mov ah, 0
        int 0x17
        loop .next
.end:   jmp done

; --- Clock: days since 1980, minutes, hours, hundredths, seconds ---
days:   dw 17165                ; 30 December 2026

clock_read:
        xor ax, ax
        int 0x1A
        or al, al
        jz .same
        inc word [cs:days]
.same:  mov ax, [cs:days]
        stosw
        ; Ticks * 5 / 91 are seconds, with 1/18.2 s in the rest
        mov ax, dx
        mov dx, cx
        mov cx, 5
        push dx
        mul cx
        mov bx, ax
        mov bp, dx
        pop ax
        mul cx
        add ax, bp
        mov dx, ax
        mov ax, bx              ; DX:AX = ticks * 5
        mov cx, 91 * 60
        div cx                  ; AX = minutes, DX = rest in 1/91 s
        push dx
        mov cl, 60
        div cl                  ; AL = hours, AH = minutes
        xchg al, ah
        stosw
        pop ax
        mov cl, 91
        div cl                  ; AL = seconds, AH = 1/91 s
        mov dl, al
        mov al, ah
        mov cl, 100
        mul cl
        mov cl, 91
        div cl
        mov ah, dl
        stosw
        jmp done

clock_write:
        mov ax, [es:di]
        mov [cs:days], ax
        mov al, [es:di + 3]     ; hours
        mov cl, 60
        mul cl
        xor bh, bh
        mov bl, [es:di + 2]
        add ax, bx
        mov cx, 1092            ; ticks for a minute, nearly
        mul cx
        push dx
        push ax
        mov al, [es:di + 5]
        mov cl, 91
        mul cl
        mov cl, 5
        xor dx, dx
        xor ch, ch
        div cx
        pop dx
        pop cx
        add dx, ax
        adc cx, 0
        mov ah, 1
        int 0x1A
        jmp done

; --- Disk ---
bpb:    dw 512
        db 2
        dw 1
        db 2
        dw 112, 720
        db 0xFD
        dw 2, 9, 2, 0
bpbs:   dw bpb

disk_init:
        mov byte [bx + 13], 1
        mov word [bx + 14], resident_end
        mov [bx + 16], cs
        mov word [bx + 18], bpbs
        mov [bx + 20], cs
        jmp done
disk_check:
        mov byte [bx + 14], 1   ; the same disk
        jmp done
disk_bpb:
        mov word [bx + 18], bpb
        mov [bx + 20], cs
        jmp done

disk_write:
        mov bp, 0x0301
        jmp short disk_do
disk_read:
        mov bp, 0x0201
disk_do:
        mov si, cx              ; how many
        mov ax, [bx + 20]       ; first sector
        mov bx, di
        or si, si
        jz .end
.next:  push ax
        xor dx, dx
        mov cx, 9
        div cx
        inc dx
        mov cl, dl
        shr ax, 1               ; AX = track, carry = side
        mov ch, al
        mov dx, 0
        adc dh, 0
        mov ax, bp
        int 0x13
        jc .bad
        pop ax
        inc ax
        add bh, 2
        dec si
        jnz .next
.end:   jmp done
.bad:   pop cx
        lds bx, [cs:request]
        mov cx, [bx + 18]
        sub cx, si
        mov [bx + 18], cx
        cmp ah, 3
        mov ax, 0x8100          ; write protected
        je .leave
        mov ax, 0x8108          ; sector not found
.leave: jmp leave_

re_init: retf

        align 16
resident_end:
; --- Start, which is not needed later --------------------------------------
init:   cli
        mov ax, cs
        mov ds, ax
        mov ss, ax
        mov sp, stack_end
        sti
        int 0x12                ; memory in KB
        mov cl, 6
        shl ax, cl
        mov es, [sysinit + 2]
        mov di, [p_memory]
        mov [es:di], ax
        mov di, [p_current]
        mov ax, [dos_at]
        mov [es:di], ax
        mov di, [p_final]
        mov ax, [p_resident]
        mov cl, 4
        shr ax, cl
        add ax, 0x70
        mov [es:di], ax
        mov di, [p_devices]
        mov word [es:di], con_dev
        mov [es:di + 2], cs
        jmp far [sysinit]
        align 16
        times 256 db 0
stack_end:
