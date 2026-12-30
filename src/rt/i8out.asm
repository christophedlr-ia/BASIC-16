; BASIC-16 runtime: B$FARI8OUT, used by QBX's FORMAT$ library (DTFMTxx.LIB)
; to get the digits of a DOUBLE.
;
; SI = the number. Returns BL = ' ' or '-', CX = the number of digits (0
; for zero), DX = the exponent (0.d1d2... x 10^DX), SI = a buffer: the
; number of digits (1 for zero) in a byte, then the digits, completed with
; zeros.

.8086
DGROUP GROUP _DATA
_DATA SEGMENT WORD PUBLIC 'DATA'
_DATA ENDS

B16_TEXT SEGMENT WORD PUBLIC 'BC_CODE'
    ASSUME CS:B16_TEXT, DS:DGROUP

EXTRN i8_digits:FAR

PUBLIC B$FARI8OUT
B$FARI8OUT PROC FAR
    push si
    call i8_digits                  ; -> { sign, count, exponent, digits }
    mov  si, ax
    mov  bx, [si]
    mov  cx, [si+2]
    mov  dx, [si+4]
    add  si, 6
    mov  ax, 1
    ret
B$FARI8OUT ENDP

B16_TEXT ENDS
END
