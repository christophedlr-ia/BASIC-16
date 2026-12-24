; BASIC-16 runtime: CLOSE, whose number of arguments varies.
.8086
B16_TEXT SEGMENT WORD PUBLIC 'BC_CODE'
ASSUME CS:B16_TEXT

EXTRN close_args:FAR

; B$CLOS(n1, n2, ..., count)
PUBLIC B$CLOS
B$CLOS PROC FAR
    inc  bp
    push bp
    mov  bp, sp
    lea  bx, [bp+6]
    push bx
    call close_args
    mov  cx, [bp+6]
    inc  cx
    shl  cx, 1
    pop  bp
    dec  bp
    pop  ax
    pop  dx
    add  sp, cx
    push dx
    push ax
    ret
B$CLOS ENDP
B16_TEXT ENDS
END
