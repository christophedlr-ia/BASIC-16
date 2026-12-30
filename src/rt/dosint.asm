; BASIC-16 runtime: software interrupts for the C code, and the vectors
; the runtime owns while a program runs: INT 23h (Ctrl+Break ends the
; program properly) and INT 24h (a device error becomes a BASIC error).

.8086

DGROUP GROUP _DATA

_DATA SEGMENT WORD PUBLIC 'DATA'
PUBLIC rt_ds, rt_crit
rt_ds    DW DGROUP
rt_crit  DW 0FFFFh                  ; INT 24h: the device error, or FFFFh
old_23   DW 0, 0
old_24   DW 0, 0
have_vec DW 0
_DATA ENDS

B16_TEXT SEGMENT WORD PUBLIC 'BC_CODE'
ASSUME CS:B16_TEXT, DS:DGROUP

EXTRN rt_exit:FAR

; int rt_intr(int n [ax], Regs *r [bx]): INT n with r's registers (ax,
; bx, cx, dx, si, di, ds, es, bp), which get the results; the carry flag
PUBLIC rt_intr
rt_intr PROC FAR
    push bp
    push si
    push di
    push ds
    push bx
    mov  BYTE PTR cs:ri_op+1, al
    jmp  SHORT ri_flush             ; (prefetch queue)
ri_flush:
    push WORD PTR [bx+12]           ; ds
    mov  ax, [bx]
    mov  cx, [bx+4]
    mov  dx, [bx+6]
    mov  si, [bx+8]
    mov  di, [bx+10]
    mov  es, [bx+14]
    mov  bp, [bx+16]
    mov  bx, [bx+2]
    pop  ds
    clc
ri_op:
    int  21h
    push bp
    push ds
    push bx
    mov  bp, sp
    ; stack: bx, ds, bp, r, the caller's ds
    mov  bx, [bp+6]
    mov  ds, [bp+8]
    mov  [bx], ax
    mov  [bx+4], cx
    mov  [bx+6], dx
    mov  [bx+8], si
    mov  [bx+10], di
    mov  [bx+14], es
    pop  ax
    mov  [bx+2], ax
    pop  ax
    mov  [bx+12], ax
    pop  ax
    mov  [bx+16], ax
    sbb  ax, ax                     ; the flags are those of INT n
    neg  ax
    pop  bx
    pop  ds
    pop  di
    pop  si
    pop  bp
    cld
    ret
rt_intr ENDP

; INT 24h: fail the call (DOS 3+), keep the error for dos_err
int24:
    push ds
    push ax
    push di
    mov  ax, DGROUP
    mov  ds, ax
    and  di, 0FFh
    mov  rt_crit, di
    pop  di
    pop  ax
    pop  ds
    mov  al, 3
    iret

; INT 23h: Ctrl+C / Ctrl+Break (DBG16 stops here)
PUBLIC rt_int23
rt_int23:
    mov  ax, DGROUP
    mov  ds, ax
    mov  es, ax
    sti
    cld
    xor  ax, ax
    push ax
    call rt_exit

PUBLIC rt_vec_on, rt_vec_off
rt_vec_on PROC FAR
    cmp  have_vec, 0
    jne  vo_done
    inc  have_vec
    push es
    push bx
    mov  ax, 3523h
    int  21h
    mov  old_23, bx
    mov  old_23+2, es
    mov  ax, 3524h
    int  21h
    mov  old_24, bx
    mov  old_24+2, es
    push ds
    push cs
    pop  ds
    mov  dx, OFFSET rt_int23
    mov  ax, 2523h
    int  21h
    mov  dx, OFFSET int24
    mov  ax, 2524h
    int  21h
    pop  ds
    pop  bx
    pop  es
vo_done:
    ret
rt_vec_on ENDP

rt_vec_off PROC FAR
    cmp  have_vec, 0
    je   vf_done
    mov  have_vec, 0
    push ds
    lds  dx, DWORD PTR old_23
    mov  ax, 2523h
    int  21h
    pop  ds
    push ds
    lds  dx, DWORD PTR old_24
    mov  ax, 2524h
    int  21h
    pop  ds
vf_done:
    ret
rt_vec_off ENDP

B16_TEXT ENDS
END
