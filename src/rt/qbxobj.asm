; BASIC-16 runtime: entry points that BC16 does not call, but that modules
; compiled by BC 7.1 do (mostly with /AH, /D and /FS), as those of the QBX
; add-on libraries: huge array elements, SWAP of far elements, the check
; made before each statement with /D.

.8086
DGROUP GROUP _DATA
_DATA SEGMENT WORD PUBLIC 'DATA'
_DATA ENDS

B16_TEXT SEGMENT WORD PUBLIC 'BC_CODE'
    ASSUME CS:B16_TEXT, DS:DGROUP

EXTRN arr_elem:FAR, B$SASS:FAR, B$ERAS:FAR

; B$HARY: the subscripts (first one first) and their number on the stack,
; BX = the descriptor: ES:BX = the element. BC's code counts on AX being
; kept (CX and DX are kept too). B$HAR1 is the same for the first of two
; elements used together.
PUBLIC B$HARY, B$HAR1
B$HAR1 LABEL FAR
B$HARY PROC FAR
    push bp
    mov  bp, sp
    push ax
    push cx
    push dx
    push si
    mov  si, [bp+6]
    push bx
    lea  ax, [bp+8]
    push ax
    push si
    call arr_elem
    mov  bx, ax
    mov  es, dx
    shl  si, 1                      ; the return address and BP go up, over
    mov  ax, [bp+4]                 ; the arguments
    mov  [bp+si+6], ax
    mov  ax, [bp+2]
    mov  [bp+si+4], ax
    mov  ax, [bp]
    mov  [bp+si+2], ax
    lea  bp, [bp+si+2]
    pop  si
    pop  dx
    pop  cx
    pop  ax
    mov  sp, bp
    pop  bp
    ret
B$HARY ENDP

; SWAP of two numbers by far address (as B$SWPN)
PUBLIC B$SWP2, B$SWP4, B$SWP8
B$SWP2 PROC FAR
    mov  cx, 1
    jmp  SHORT swap_words
B$SWP2 ENDP
B$SWP4 PROC FAR
    mov  cx, 2
    jmp  SHORT swap_words
B$SWP4 ENDP
B$SWP8 PROC FAR
    mov  cx, 4
swap_words LABEL NEAR
    push bp
    mov  bp, sp
    push si
    push di
    push ds
    lds  si, [bp+6]
    les  di, [bp+10]
    cld
sw_next:
    mov  ax, es:[di]
    xchg ax, [si]
    stosw
    inc  si
    inc  si
    loop sw_next
    pop  ds
    pop  di
    pop  si
    pop  bp
    ret  8
B$SWP8 ENDP

; B$SASF: B$SASS, when the source is freed next; B$ERS1: B$ERAS of a
; local string array
PUBLIC B$SASF, B$ERS1
B$SASF PROC FAR
    jmp  B$SASS
B$SASF ENDP
B$ERS1 PROC FAR
    jmp  B$ERAS
B$ERS1 ENDP

; /D, before each statement: DOS checks Ctrl+C (INT 23h ends the program)
PUBLIC B$LINA
B$LINA PROC FAR
    mov  ah, 0Bh
    int  21h
    ret
B$LINA ENDP

B16_TEXT ENDS
END
