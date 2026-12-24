; BASIC-16 runtime: ISAM's entry points with a variable number of arguments.
; The C function gets the address of the last word pushed.

.8086
B16_TEXT SEGMENT WORD PUBLIC 'BC_CODE'
ASSUME CS:B16_TEXT
EXTRN is_seek:FAR, is_index:FAR
PUBLIC B$ISEK, B$SIND

; SEEKEQ, SEEKGE, SEEKGT n, keys: n, the keys, their size, 0 / 4 / 8
B$ISEK PROC FAR
    inc  bp
    push bp
    mov  bp, sp
    lea  bx, [bp+6]
    push bx
    call is_seek
    mov  cx, [bp+8]
    add  cx, 6
    jmp  SHORT leave_n
B$ISEK ENDP

; CREATEINDEX n, i$, unique, columns: ..., the number of columns
B$SIND PROC FAR
    inc  bp
    push bp
    mov  bp, sp
    lea  bx, [bp+6]
    push bx
    call is_index
    mov  cx, [bp+6]
    shl  cx, 1
    add  cx, 8
leave_n:
    pop  bp
    dec  bp
    pop  bx
    pop  dx
    add  sp, cx
    push dx
    push bx
    ret
B$SIND ENDP

B16_TEXT ENDS
END
