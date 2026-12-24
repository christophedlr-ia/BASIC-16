; BASIC-16 runtime: the floating point calculations of graphics (a 387 is
; there: see fpu.asm). Arguments in registers, see gfx.h.

.8086
.387
DGROUP GROUP _DATA
_DATA SEGMENT WORD PUBLIC 'DATA'
g_long  DD 0
g_word  DW 0
g_64k   DD 65536.0
g_four  DD 4.0
g_180   DD 180.0
g_half  DD 0.5
_DATA ENDS

B16_TEXT SEGMENT WORD PUBLIC 'BC_CODE'
ASSUME CS:B16_TEXT, DS:DGROUP
PUBLIC g_slope, g_map, g_inv, g_scale, g_cmp, g_round, g_add, g_float, g_fix, g_oct, g_rot

; ST0 -> DX:AX, rounded (80000000h if it does not fit)
to_long:
    fistp g_long
    fwait
    mov  ax, WORD PTR g_long
    mov  dx, WORD PTR g_long+2
    retn

; long g_map(w [si], base [di], scale [bx], neg [ax]): (w - base) x scale,
; or (base - w) x scale
g_map PROC FAR
    fld  DWORD PTR [si]
    fsub DWORD PTR [di]
    or   ax, ax
    jz   gm_mul
    fchs
gm_mul:
    fmul QWORD PTR [bx]
    call to_long
    ret
g_map ENDP

; void g_inv(p [ax], inv [bx], base [di], neg [cx], out [si]):
; out = base + p x inv, or base - p x inv
g_inv PROC FAR
    mov  g_word, ax
    fild g_word
    fmul QWORD PTR [bx]
    or   cx, cx
    jz   gi_add
    fchs
gi_add:
    fadd DWORD PTR [di]
    fstp DWORD PTR [si]
    fwait
    ret
g_inv ENDP

; void g_scale(a [si], b [di], n [ax], scale [bx], inv [cx]):
; scale = n / (b - a), inv = (b - a) / n
g_scale PROC FAR
    mov  g_word, ax
    fld  DWORD PTR [di]
    fsub DWORD PTR [si]
    fild g_word
    fld  st(0)
    fdiv st, st(2)
    fstp QWORD PTR [bx]
    fdivp st(1), st
    mov  bx, cx
    fstp QWORD PTR [bx]
    fwait
    ret
g_scale ENDP

; int g_cmp(a [si], b [di]): -1, 0 or 1
g_cmp PROC FAR
    fld  DWORD PTR [si]
    fcomp DWORD PTR [di]
    fstsw ax
    sahf
    mov  ax, 0
    je   gc_ret
    inc  ax
    ja   gc_ret
    mov  ax, -1
gc_ret:
    ret
g_cmp ENDP

; long g_slope(long a, long b, int n), on the stack, first one first:
; a x n / b, rounded (halves away from 0); if b is not an INTEGER, a / b is
; a 16.16 number (cut), and halves go up: both as observed with BC 7.1
g_slope PROC FAR
    push bp
    mov  bp, sp
    sub  sp, 4
    fstcw [bp-2]
    fwait
    mov  ax, [bp-2]
    or   ax, 0F00h                  ; cut, 64 bits
    mov  [bp-4], ax
    fldcw [bp-4]
    fild DWORD PTR [bp+12]
    mov  dx, [bp+8]
    shl  dx, 1
    mov  dx, [bp+10]
    adc  dx, 0
    jnz  gs_long
    fimul WORD PTR [bp+6]
    fidiv DWORD PTR [bp+8]
    ftst
    fstsw ax
    sahf
    jb   gs_neg
    fadd g_half
    jmp  gs_done
gs_neg:
    fsub g_half
    jmp  gs_done
gs_long:
    fmul g_64k
    fidiv DWORD PTR [bp+8]
    frndint
    fimul WORD PTR [bp+6]
    fdiv g_64k
    fadd g_half
    and  ax, 0F7FFh                 ; down
    mov  [bp-4], ax
    fldcw [bp-4]
gs_done:
    fistp g_long
    fwait
    fldcw [bp-2]
    mov  ax, WORD PTR g_long
    mov  dx, WORD PTR g_long+2
    mov  sp, bp
    pop  bp
    ret  10
g_slope ENDP

; long g_round(a [si])
g_round PROC FAR
    fld  DWORD PTR [si]
    call to_long
    ret
g_round ENDP

; void g_add(a [si], b [di]): a += b
g_add PROC FAR
    fld  DWORD PTR [si]
    fadd DWORD PTR [di]
    fstp DWORD PTR [si]
    fwait
    ret
g_add ENDP

; void g_float(n [ax], a [si])
g_float PROC FAR
    mov  g_word, ax
    fild g_word
    fstp DWORD PTR [si]
    fwait
    ret
g_float ENDP

; long g_fix(a [si], recip [ax]): a or 1 / a, x 65536
g_fix PROC FAR
    fld  DWORD PTR [si]
    or   ax, ax
    jz   gx_mul
    fld1
    fdivrp st(1), st
gx_mul:
    fmul g_64k
    call to_long
    ret
g_fix ENDP

; int g_oct(t [si], r [ax], m [di]): the octant (0-7) of the angle t, and
; m = r x the smaller of |sin t| and |cos t|
g_oct PROC FAR
    push cx
    mov  g_word, ax
    fld  DWORD PTR [si]
    fabs
    ; t / (pi / 4), cut to an integer
    fld  st(0)
    fmul g_four
    fldpi
    fdivp st(1), st
    push ax
    push bp
    mov  bp, sp
    fstcw [bp+2]
    fwait
    mov  cx, [bp+2]
    or   WORD PTR [bp+2], 0C00h
    fldcw [bp+2]
    fistp g_long
    fwait
    mov  [bp+2], cx
    fldcw [bp+2]
    pop  bp
    pop  ax
    mov  cx, WORD PTR g_long
    cmp  cx, 7
    jbe  go_oct
    mov  cx, 7
go_oct:
    fsincos
    fabs
    fxch
    fabs
    fcom
    fstsw ax
    sahf
    jbe  go_min
    fxch
go_min:
    fimul g_word
    fistp WORD PTR [di]
    fstp st(0)
    fwait
    mov  ax, cx
    pop  cx
    ret
g_oct ENDP

; void g_rot(deg [ax], xy [si], fix [bx]): turns the vector (INTEGERs, y
; down) by deg degrees; fix: height / width of a pixel step x 65536
g_rot PROC FAR
    mov  g_word, ax
    fild g_word
    fldpi
    fmulp st(1), st
    fdiv g_180
    fsincos                         ; cos, sin
    fild DWORD PTR [bx]
    fdiv g_64k                      ; a, cos, sin
    fild WORD PTR [si]              ; x, a, cos, sin
    fild WORD PTR [si+2]
    fchs                            ; y (up), x, a, cos, sin
    ; new x = x cos - (y / a) sin
    fld  st(1)
    fmul st, st(4)
    fld  st(1)
    fdiv st, st(4)
    fmul st, st(6)
    fsubp st(1), st
    fistp WORD PTR [si]
    ; new y = x a sin + y cos
    fmul st, st(3)                  ; y cos, x, a, cos, sin
    fxch
    fmul st, st(2)
    fmul st, st(4)                  ; x a sin, y cos, a, cos, sin
    faddp st(1), st
    fchs
    fistp WORD PTR [si+2]
    fstp st(0)
    fstp st(0)
    fstp st(0)
    fwait
    ret
g_rot ENDP

; SCREEN mode, switch, active page, visible page: words like COLOR's
EXTRN scr_mode:FAR
PUBLIC B$CSCN
B$CSCN PROC FAR
    inc  bp
    push bp
    mov  bp, sp
    lea  bx, [bp+6]
    push bx
    call scr_mode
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
B$CSCN ENDP

B16_TEXT ENDS
END
