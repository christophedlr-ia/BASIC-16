; BASIC-16 runtime: chain_exec: replaces the program by another one (RUN
; f$, CHAIN). DOS cannot do that: a stub is copied to the start of the
; program's memory, the rest is given back, and the stub runs the program
; and ends with its exit code.
.8086
DGROUP GROUP _DATA
_DATA SEGMENT WORD PUBLIC 'DATA'
EXTRN rt_psp:WORD
_DATA ENDS
B16_TEXT SEGMENT WORD PUBLIC 'BC_CODE'
ASSUME CS:B16_TEXT, DS:DGROUP

STUBMAX EQU 512

; the stub runs at PSP+10h:0, its stack at the end of STUBMAX bytes
stub:
    mov  ax, cs
    mov  ds, ax
    cli
    mov  ss, ax
    mov  sp, STUBMAX
    sti
    mov  ah, 4Ah                    ; keep the PSP and the stub
    mov  bx, 10h + STUBMAX / 16
    int  21h
    push ds
    pop  es
    mov  bx, s_block - stub
    mov  dx, s_path - stub
    mov  ax, 4B00h
    int  21h
    mov  ah, 4Dh
    int  21h                        ; AL = its exit code
    mov  ah, 4Ch
    int  21h
s_block:
    DW 0
    DW s_tail - stub, 0, 5Ch, 0, 6Ch, 0
s_tail:
    DB 0, 13
s_path LABEL BYTE
stub_end:

PUBLIC chain_exec
; SI = the path
chain_exec PROC FAR
    mov  ax, rt_psp
    mov  dx, ax
    add  ax, 10h
    mov  es, ax
    cld
    ; the stub's own far pointers and the path go after a copy on the stack
    ; area of the runtime: the code below must not be overwritten, so it
    ; copies the path first, then the stub
    mov  di, s_path - stub
cx_path:
    lodsb
    stosb
    or   al, al
    jnz  cx_path
    push cs
    pop  ds
    ASSUME DS:NOTHING
    mov  si, OFFSET stub
    xor  di, di
    mov  cx, stub_end - stub
    mov  bx, es
    mov  es, dx                     ; the stub needs ES = the PSP
    push bx
    xor  ax, ax
    push ax                         ; -> the stub
    mov  es, bx
    mov  WORD PTR es:[STUBMAX - 2], dx
    rep  movsb
    mov  WORD PTR es:[s_block - stub + 4], bx
    mov  WORD PTR es:[s_block - stub + 8], dx
    mov  WORD PTR es:[s_block - stub + 12], dx
    mov  es, dx
    ret
chain_exec ENDP
B16_TEXT ENDS
END
