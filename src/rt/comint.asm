; BASIC-16 runtime: serial ports: the receive interrupt handlers. Each one
; puts the bytes in a 512-byte ring (com.c).
.8086
DGROUP GROUP _DATA
_DATA SEGMENT WORD PUBLIC 'DATA'
EXTRN b$EVTFLG:WORD
PUBLIC com_port
; per port: base I/O address (0: closed), ring, head (in), tail (out),
; ON COM active, bytes received since the last check
com_port DW 0, 0, 0, 0, 0, 0
         DW 0, 0, 0, 0, 0, 0
_DATA ENDS
B16_TEXT SEGMENT WORD PUBLIC 'BC_CODE'
ASSUME CS:B16_TEXT, DS:DGROUP
PUBLIC com_isr1, com_isr2
com_isr1:
    push si
    mov  si, OFFSET DGROUP:com_port
    jmp  SHORT com_isr
com_isr2:
    push si
    mov  si, OFFSET DGROUP:com_port+12
com_isr:
    push ax
    push bx
    push dx
    push ds
    mov  ax, DGROUP
    mov  ds, ax
ci_next:
    mov  dx, [si]
    or   dx, dx
    jz   ci_done
    add  dx, 5
    in   al, dx                     ; line status
    test al, 1
    jz   ci_done
    mov  dx, [si]
    in   al, dx
    mov  bx, [si+4]
    push bx
    inc  bx
    and  bx, 511
    cmp  bx, [si+6]
    je   ci_full                    ; the byte is lost
    mov  [si+4], bx
    pop  bx
    add  bx, [si+2]
    mov  [bx], al
    inc  WORD PTR [si+10]
    cmp  WORD PTR [si+8], 0
    je   ci_next
    mov  b$EVTFLG, 1
    jmp  ci_next
ci_full:
    pop  bx
    jmp  ci_next
ci_done:
    mov  al, 20h
    out  20h, al
    pop  ds
    pop  dx
    pop  bx
    pop  ax
    pop  si
    iret
B16_TEXT ENDS
END
