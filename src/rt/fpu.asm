; BASIC-16 runtime: floating point and CURRENCY.
;
; BC writes the 8087 instructions as the emulator interrupts INT 34h-3Bh
; (ESC D8h-DFh), INT 3Ch (ESC with a segment override) and INT 3Dh
; (FWAIT). Each handler rewrites the instruction in the caller's code as
; the real one (FWAIT, then the ESC opcode), and returns to it: the code
; then runs on the coprocessor at full speed. A coprocessor (387 or later)
; is therefore needed; without one, the first floating-point instruction
; gives "Advanced feature unavailable".
;
; Values: SINGLE and DOUBLE in ST0; CURRENCY (a 64-bit integer, 10000
; times the value) on the CPU stack, low word at the lowest address. See
; the wiki pages "Code Generation" and "Runtime".

.8086
.387

DGROUP GROUP _DATA, _BSS

_DATA SEGMENT WORD PUBLIC 'DATA'
PUBLIC FIDRQQ, FIERQQ, FIWRQQ, FIARQQ, FJARQQ, FICRQQ, FJCRQQ, FISRQQ, FJSRQQ
FIDRQQ = 0          ; BC's objects name these: no fixup uses them
FIERQQ = 0
FIWRQQ = 0
FIARQQ = 0
FJARQQ = 0
FICRQQ = 0
FJCRQQ = 0
FISRQQ = 0
FJSRQQ = 0
f_10000  DD 10000.0
f_2p31   DD 4F000000h               ; 2^31
f_half   DD 0.5
; powers of ten 10^(2^i), i = 0..8, as 80-bit reals (nearest)
p10 LABEL TBYTE
    DB 000h, 000h, 000h, 000h, 000h, 000h, 000h, 0A0h, 002h, 040h  ; 1E1
    DB 000h, 000h, 000h, 000h, 000h, 000h, 000h, 0C8h, 005h, 040h  ; 1E2
    DB 000h, 000h, 000h, 000h, 000h, 000h, 040h, 09Ch, 00Ch, 040h  ; 1E4
    DB 000h, 000h, 000h, 000h, 000h, 020h, 0BCh, 0BEh, 019h, 040h  ; 1E8
    DB 000h, 000h, 000h, 004h, 0BFh, 0C9h, 01Bh, 08Eh, 034h, 040h  ; 1E16
    DB 09Eh, 0B5h, 070h, 02Bh, 0A8h, 0ADh, 0C5h, 09Dh, 069h, 040h  ; 1E32
    DB 0D5h, 0A6h, 0CFh, 0FFh, 049h, 01Fh, 078h, 0C2h, 0D3h, 040h  ; 1E64
    DB 0E0h, 08Ch, 0E9h, 080h, 0C9h, 047h, 0BAh, 093h, 0A8h, 041h  ; 1E128
    DB 08Eh, 0DEh, 0F9h, 09Dh, 0FBh, 0EBh, 07Eh, 0AAh, 051h, 043h  ; 1E256
fpu_ok   DW 0           ; 1: a coprocessor is there
_DATA ENDS

_BSS SEGMENT WORD PUBLIC 'BSS'
old_vec  DW 20 DUP (?)  ; INT 34h-3Dh
f_cw     DW ?           ; control word saved by setround
f_tmp    DW ?
f_sw     DW ?
f_bcd    DT ?
f_q      DQ ?
_BSS ENDS

B16_TEXT SEGMENT WORD PUBLIC 'BC_CODE'
ASSUME CS:B16_TEXT, DS:DGROUP, SS:DGROUP

EXTRN rt_error:FAR, cy_mul:FAR

; ---------------------------------------------------------------------
; Start and end

; fp_init(): finds the coprocessor, installs INT 34h-3Dh
PUBLIC fp_init
fp_init PROC FAR
    push si
    push di
    push es
    fninit
    mov  f_tmp, 5A5Ah
    fnstsw f_tmp
    mov  ax, f_tmp
    or   al, al
    jnz  fi_vec
    fnstcw f_tmp
    mov  ax, f_tmp
    and  ax, 103Fh
    cmp  ax, 003Fh
    jne  fi_vec
    mov  fpu_ok, 1
    ; exceptions masked, round to nearest, 64-bit precision (as after
    ; FNINIT): BC's emulator computes in the same way
fi_vec:
    mov  si, OFFSET DGROUP:old_vec
    mov  di, OFFSET emu_table
    mov  al, 34h
fi_next:
    push ax
    mov  ah, 35h
    int  21h
    mov  [si], bx
    mov  [si+2], es
    add  si, 4
    pop  ax
    push ax
    push ds
    mov  dx, cs:[di]
    push cs
    pop  ds
    mov  ah, 25h
    int  21h
    pop  ds
    pop  ax
    add  di, 2
    inc  al
    cmp  al, 3Eh
    jb   fi_next
    pop  es
    pop  di
    pop  si
    ret
fp_init ENDP

; fp_term(): puts the vectors back
PUBLIC fp_term
fp_term PROC FAR
    push si
    mov  si, OFFSET DGROUP:old_vec
    mov  al, 34h
ft_next:
    mov  dx, [si]
    mov  cx, [si+2]
    or   cx, cx
    jz   ft_skip
    push ds
    mov  ds, cx
    mov  ah, 25h
    int  21h
    pop  ds
ft_skip:
    add  si, 4
    inc  al
    cmp  al, 3Eh
    jb   ft_next
    pop  si
    ret
fp_term ENDP

; ---------------------------------------------------------------------
; Emulator interrupts: rewrite "CD 3x" as the real instruction

emu_table DW emu_esc, emu_esc, emu_esc, emu_esc, emu_esc, emu_esc
          DW emu_esc, emu_esc, emu_seg, emu_wait

; INT 34h-3Bh: CD 3x modrm -> 9B (D8h + x - 4) modrm
emu_esc:
    push bp
    mov  bp, sp
    push ds
    push si
    push ax
    call emu_start
    mov  al, [si+1]
    add  al, 0D8h - 34h
    mov  byte ptr [si], 9Bh
    mov  [si+1], al
    jmp  emu_done
; INT 3Ch: CD 3C xx modrm, xx = segment in bits 7-6 (DS, SS, CS, ES)
; and the ESC opcode's low 3 bits -> 9B prefix (D8h + low bits) modrm
emu_seg:
    push bp
    mov  bp, sp
    push ds
    push si
    push ax
    call emu_start
    mov  al, [si+2]
    mov  ah, al
    and  ah, 7
    or   ah, 0D8h
    mov  [si+2], ah
    mov  ah, 3Eh                    ; DS:
    rol  al, 1
    rol  al, 1
    and  al, 3
    jz   es_set
    mov  ah, 36h                    ; SS:
    dec  al
    jz   es_set
    mov  ah, 2Eh                    ; CS:
    dec  al
    jz   es_set
    mov  ah, 26h                    ; ES:
es_set:
    mov  byte ptr [si], 9Bh
    mov  [si+1], ah
    jmp  emu_done
; INT 3Dh: CD 3D -> 9B 90 (FWAIT; NOP)
emu_wait:
    push bp
    mov  bp, sp
    push ds
    push si
    push ax
    call emu_start
    mov  word ptr [si], 909Bh
emu_done:
    mov  [bp+2], si                 ; run the instruction again
    pop  ax
    pop  si
    pop  ds
    pop  bp
    iret

; DS:SI = the INT instruction of the interrupted code; no coprocessor:
; "Advanced feature unavailable"
emu_start:
    mov  ax, DGROUP
    mov  ds, ax
    cmp  fpu_ok, 0
    je   emu_none
    mov  si, [bp+2]
    sub  si, 2
    mov  ds, [bp+4]
    ret
emu_none:
    sti
    mov  ax, 73
    push ax
    call rt_error

; ---------------------------------------------------------------------
; Rounding control: AX = the RC bits (0 nearest, 0400h down, 0C00h chop)

setround:
    fstcw f_cw
    fwait
    push ax
    mov  ax, f_cw
    and  ax, 0F3FFh
    pop  bx
    or   ax, bx
    mov  f_tmp, ax
    fldcw f_tmp
    ret
oldround:
    fldcw f_cw
    ret

; ST0 = ST0 rounded to a SINGLE (too large: infinite, as in QBX with a
; coprocessor, which does not check the results of the functions)
round4:
    fstp dword ptr f_q
    fld  dword ptr f_q
    retf

; CF set if ST0 is a NaN or an infinity; AH = the FXAM condition bits
; (04h: C2 set, an infinity; 02h: C1, negative)
xam:
    fxam
    fstsw f_sw
    fwait
    mov  ax, f_sw
    test ah, 40h                    ; C3: zero, empty, denormal
    jnz  xam_fin
    test ah, 1                      ; C0: NaN or infinity
    jz   xam_fin
    stc
    ret
xam_fin:
    clc
    ret
ovf:
    mov  ax, 6                      ; Overflow
    push ax
    call rt_error
illfn:
    mov  ax, 5                      ; Illegal function call
    push ax
    call rt_error

; ST0 = ST0 * 10^AX (AX signed); uses ST1
PUBLIC scale10
scale10:
    push si
    push cx
    mov  cx, ax
    or   ax, ax
    jns  sc_pos
    neg  ax
sc_pos:
    fld1
    mov  si, OFFSET DGROUP:p10
sc_bit:
    or   ax, ax
    jz   sc_apply
    shr  ax, 1
    jnc  sc_skip
    fld  tbyte ptr [si]
    fmulp st(1), st
sc_skip:
    add  si, 10
    cmp  si, OFFSET DGROUP:p10 + 90
    jb   sc_bit
sc_apply:
    or   cx, cx
    js   sc_div
    fmulp st(1), st
    jmp  sc_end
sc_div:
    fdivp st(1), st
sc_end:
    pop  cx
    pop  si
    ret

; ---------------------------------------------------------------------
; Helpers for the C code (Watcom register calling)

; int fp_digits(const void *v [si], int kind [ax], int ndig [cx],
;               char *out [di]): the ndig decimal digits of |v| (SINGLE
; if kind is 4, else DOUBLE), rounded half up, in out; returns the
; exponent e (|v| = d1.d2... x 10^e), or 8000h for 0
PUBLIC fp_digits
fp_digits PROC FAR
    push bp
    mov  bp, sp
    sub  sp, 4
    cmp  ax, 4
    jne  fd_dbl
    fld  dword ptr [si]
    jmp  fd_go
fd_dbl:
    fld  qword ptr [si]
fd_go:
    fabs
    ftst
    fstsw f_sw
    fwait
    mov  ax, f_sw
    sahf
    jne  fd_nz
    fstp st(0)
    mov  byte ptr [di], '0'
    mov  ax, 8000h
    jmp  fd_ret
fd_nz:
    ; e = floor(log10 |v|)
    fld  st(0)
    fldlg2
    fxch
    fyl2x
    mov  ax, 0400h
    call setround
    frndint
    call oldround
    fistp word ptr [bp-2]
    fwait
    mov  word ptr [bp-4], 4         ; tries
fd_try:
    ; y = round(|v| * 10^(ndig-1-e))
    fld  st(0)
    mov  ax, cx
    dec  ax
    sub  ax, [bp-2]
    call scale10
    fadd f_half
    mov  ax, 0C00h
    call setround
    frndint
    call oldround
    ; y >= 10^ndig: one more integer digit
    fld  st(0)
    mov  ax, cx
    push cx
    fld1
    call scale10
    fcompp
    fstsw f_sw
    fwait
    pop  cx
    mov  ax, f_sw
    sahf
    ja   fd_low                     ; 10^ndig > y
    fstp st(0)
    inc  word ptr [bp-2]
    dec  word ptr [bp-4]
    jnz  fd_try
    jmp  fd_bcd_
fd_low:
    ; y < 10^(ndig-1): one less
    fld  st(0)
    mov  ax, cx
    dec  ax
    fld1
    call scale10
    fcompp
    fstsw f_sw
    fwait
    mov  ax, f_sw
    sahf
    jbe  fd_bcd                     ; 10^(ndig-1) <= y
    fstp st(0)
    dec  word ptr [bp-2]
    dec  word ptr [bp-4]
    jnz  fd_try
fd_bcd_:                            ; (given up: cannot happen)
    fld  st(0)
fd_bcd:
    fbstp f_bcd
    fstp st(0)
    fwait
    ; digit i (0 = first) is BCD digit ndig-1-i
    xor  bx, bx
fd_dig:
    mov  ax, cx
    dec  ax
    sub  ax, bx                     ; digit position from the right
    push bx
    mov  bx, ax
    shr  bx, 1
    mov  dl, byte ptr f_bcd[bx]
    pop  bx
    test al, 1
    jz   fd_lo
    shr  dl, 1
    shr  dl, 1
    shr  dl, 1
    shr  dl, 1
fd_lo:
    and  dl, 0Fh
    add  dl, '0'
    mov  [di+bx], dl
    inc  bx
    cmp  bx, cx
    jb   fd_dig
    mov  ax, [bp-2]
fd_ret:
    mov  sp, bp
    pop  bp
    ret
fp_digits ENDP

; int fp_make(const ushort *m [si], int e [ax], void *out [di],
;             int kind [cx]): out = m * 10^e (m: 64-bit, below 2^63) as a
; SINGLE (kind 4) or DOUBLE; returns 1 on overflow
PUBLIC fp_make
fp_make PROC FAR
    fild qword ptr [si]
    call scale10
    fnclex
    cmp  cx, 4
    jne  fm_dbl
    fstp dword ptr [di]
    jmp  fm_chk
fm_dbl:
    fstp qword ptr [di]
fm_chk:
    fstsw f_sw
    fwait
    mov  ax, f_sw
    and  ax, 8                      ; OE
    mov  cl, 3
    shr  ax, cl
    ret
fp_make ENDP

; void fp_cy_double(const void *cy [si], double *out [di]): out = cy
PUBLIC fp_long, fp_single, fp_double
; DX:AX = the DOUBLE at SI, rounded
fp_long PROC FAR
    fld  qword ptr [si]
    fistp dword ptr f_bcd
    fwait
    mov  ax, word ptr f_bcd
    mov  dx, word ptr f_bcd+2
    ret
fp_long ENDP
; the DOUBLE at SI as a SINGLE at DI
fp_single PROC FAR
    fld  qword ptr [si]
    fstp dword ptr [di]
    fwait
    ret
fp_single ENDP
; the SINGLE at SI as a DOUBLE at DI
fp_double PROC FAR
    fld  dword ptr [si]
    fstp qword ptr [di]
    fwait
    ret
fp_double ENDP

PUBLIC fp_cy_double
fp_cy_double PROC FAR
    fild qword ptr [si]
    fdiv f_10000
    fstp qword ptr [di]
    fwait
    ret
fp_cy_double ENDP

; int fp_double_cy(const double *d [si], void *cy [di]): cy = CCUR(d);
; returns 1 on overflow
PUBLIC fp_double_cy
fp_double_cy PROC FAR
    fld  qword ptr [si]
    fmul f_10000
    call to_cy
    ret
fp_double_cy ENDP

; ST0 -> 64-bit at DS:DI (rounded to even), AX = 1 on overflow
to_cy:
    fnclex
    fistp qword ptr [di]
    fstsw f_sw
    fwait
    mov  ax, f_sw
    and  ax, 1                      ; IE
    ret

; ---------------------------------------------------------------------
; SINGLE and DOUBLE entry points

; B$FCMP: compares ST0 with ST1, pops both; flags of an unsigned
; comparison (JB: ST0 < ST1)
PUBLIC B$FCMP
B$FCMP PROC FAR
    fcompp
    fstsw f_sw
    fwait
    mov  ax, f_sw
    sahf
    ret
B$FCMP ENDP

; B$FIL2: ST0 = AX; B$FILD: ST0 = DX:AX
PUBLIC B$FIL2, B$FILD
B$FIL2 PROC FAR
    mov  f_tmp, ax
    fild word ptr f_tmp
    ret
B$FIL2 ENDP
B$FILD PROC FAR
    mov  word ptr f_q, ax
    mov  word ptr f_q+2, dx
    fild dword ptr f_q
    ret
B$FILD ENDP

; B$FIS2: AX = ST0 rounded (popped); B$FIST: DX:AX
PUBLIC B$FIS2, B$FIST
B$FIS2 PROC FAR
    fistp word ptr f_tmp            ; too large: 8000h, no error
    fwait
    mov  ax, f_tmp
    ret
B$FIS2 ENDP
B$FIST PROC FAR
    fistp dword ptr f_q
    fwait
    mov  ax, word ptr f_q
    mov  dx, word ptr f_q+2
    ret
B$FIST ENDP

; B$FUST: AX = the low word of ST0 rounded (popped): an address (PEEK)
PUBLIC B$FUST
B$FUST PROC FAR
    fistp dword ptr f_q
    fwait
    mov  ax, word ptr f_q
    ret
B$FUST ENDP

; INT and FIX on ST0
PUBLIC B$INT4, B$INT8, B$FIX4, B$FIX8
B$INT4 PROC FAR
B$INT4 ENDP
B$INT8 PROC FAR
    mov  ax, 0400h
    jmp  rnd_st
B$INT8 ENDP
B$FIX4 PROC FAR
B$FIX4 ENDP
B$FIX8 PROC FAR
    mov  ax, 0C00h
rnd_st:
    call setround
    frndint
    call oldround
    ret
B$FIX8 ENDP

; SGN on ST0: -1, 0 or 1
PUBLIC B$SGN4, B$SGN8
B$SGN4 PROC FAR
B$SGN4 ENDP
B$SGN8 PROC FAR
    call xam
    jnc  sg_test
    test ah, 4
    jz   sg_nan                     ; SGN of a NaN is that NaN
sg_test:
    ftst
    fstsw f_sw
    fstp st(0)
    fwait
    mov  ax, f_sw
    sahf
    je   sg_zero
    fld1
    jb   sg_neg
    ret
sg_neg:
    fchs
    ret
sg_zero:
    fldz
sg_nan:
    ret
B$SGN8 ENDP

PUBLIC B$SIN4, B$SIN8, B$COS4, B$COS8, B$TAN4, B$TAN8, B$ATN4, B$ATN8
; the argument of SIN, COS and TAN: Illegal function call unless it is
; finite and below 2^31 in absolute value
trig_arg:
    call xam
    jc   trig_bad
    fld  st(0)
    fabs
    fcomp f_2p31
    fstsw f_sw
    fwait
    mov  ax, f_sw
    sahf
    jae  trig_bad
    ret
trig_bad:
    jmp  illfn
B$SIN4 PROC FAR
    call trig_arg
    fsin
    jmp  round4
B$SIN4 ENDP
B$SIN8 PROC FAR
    call trig_arg
    fsin
    ret
B$SIN8 ENDP
B$COS4 PROC FAR
    call trig_arg
    fcos
    jmp  round4
B$COS4 ENDP
B$COS8 PROC FAR
    call trig_arg
    fcos
    ret
B$COS8 ENDP
B$TAN4 PROC FAR
    call trig_arg
    fptan
    fstp st(0)
    jmp  round4
B$TAN4 ENDP
B$TAN8 PROC FAR
    call trig_arg
    fptan
    fstp st(0)
    ret
B$TAN8 ENDP
B$ATN4 PROC FAR
    call atn
    jmp  round4
B$ATN4 ENDP
B$ATN8 PROC FAR
    call atn
    ret
B$ATN8 ENDP
atn:
    call xam
    jc   trig_bad
    fld1
    fpatan
    ret

; EXP: e^x = 2^(x log2 e)
PUBLIC B$EXP4, B$EXP8
B$EXP4 PROC FAR
    call exp2e
    jmp  round4
B$EXP4 ENDP
B$EXP8 PROC FAR
    call exp2e
    ret
B$EXP8 ENDP
exp2e:
    fldl2e
    fmulp st(1), st
; ST0 = 2^ST0 as QBX computes it: NaN gives 0, +infinity Overflow,
; -infinity 0, a too large result infinity
exp2_chk:
    call xam
    jnc  pow2
    test ah, 4
    jz   e2_zero                    ; NaN
    test ah, 2
    jz   e2_ovf                     ; +infinity
e2_zero:
    fstp st(0)
    fldz
    ret
e2_ovf:
    jmp  ovf
; ST0 = 2^ST0
pow2:
    fld  st(0)
    frndint
    fsub st(1), st
    fxch
    f2xm1
    fld1
    faddp st(1), st
    fscale
    fstp st(1)
    ret

; LOG: x > 0
PUBLIC B$LOG4, B$LOG8
B$LOG4 PROC FAR
    call ln
    jmp  round4
B$LOG4 ENDP
B$LOG8 PROC FAR
    call ln
    ret
B$LOG8 ENDP
ln:
    call xam
    jc   ln_bad
    ftst
    fstsw f_sw
    fwait
    mov  ax, f_sw
    sahf
    jbe  ln_bad
    fldln2
    fxch
    fyl2x
    ret
ln_bad:
    jmp  illfn

; x ^ y: ST0 = x (base), ST1 = y (exponent)
PUBLIC B$POW4, B$POW8
B$POW4 PROC FAR
    call power
    jmp  round4
B$POW4 ENDP
B$POW8 PROC FAR
    call power
    ret
B$POW8 ENDP
; ST0 sign test: flags of ST0 compared with 0 (unordered: ZF, PF, CF)
tst0:
    ftst
    fstsw f_sw
    fwait
    mov  ax, f_sw
    sahf
    ret
; ST0 = x (base), ST1 = y (exponent): ST0 = x ^ y, as QBX computes it
power:
    push bp
    mov  bp, sp
    sub  sp, 4
    fld  st(1)                      ; y x y
    fld  st(0)
    frndint                         ; r y x y
    fcompp                          ; x y
    fstsw f_sw
    fwait
    mov  ax, f_sw
    sahf
    jp   pw_real                    ; y is a NaN
    jne  pw_real
    fld  st(1)
    fnclex
    fistp dword ptr [bp-4]          ; x y
    fstsw f_sw
    fwait
    test f_sw, 1
    jnz  pw_big
    ; an integer exponent n of at most 2^31: repeated squaring (exact for
    ; small values, negative bases work, too large: infinity)
    fstp st(1)                      ; ST0 = x
    call xam                        ; (changes AX)
    pushf
    mov  ax, [bp-4]
    mov  dx, [bp-2]
    mov  bx, ax
    or   bx, dx
    jz   pw_one0                    ; x ^ 0 = 1
    popf
    jnc  pw_finite
    ; x infinite or NaN: Overflow, but infinity ^ -n = 0
    or   dx, dx
    jns  pw_ovf
    fxam                            ; an infinity (C2), not a NaN
    fstsw f_sw
    fwait
    test byte ptr f_sw+1, 4
    jz   pw_ovf
    fstp st(0)
    fldz
    jmp  pw_done
pw_one0:
    popf
pw_one:
    fstp st(0)
    fld1
    jmp  pw_done
pw_finite:
    xor  cx, cx                     ; 1: negative exponent
    or   dx, dx
    jns  pw_abs
    inc  cx
    push ax
    call tst0
    pop  ax
    je   pw_bad                     ; 0 ^ -n
    neg  ax
    adc  dx, 0
    neg  dx
pw_abs:
    fld1                            ; ST0 = r, ST1 = x
pw_loop:
    mov  bx, ax
    or   bx, dx
    jz   pw_int_end
    shr  dx, 1
    rcr  ax, 1
    jnc  pw_sq
    fmul st, st(1)
pw_sq:
    fxch
    fmul st, st(0)
    fxch
    jmp  pw_loop
pw_int_end:
    fstp st(1)
    jcxz pw_done
    fld1
    fdivrp st(1), st
    jmp  pw_done
pw_big:
    ; y integral, beyond 2^31 or infinite: |x| ^ y, Overflow if infinite
    fxch                            ; y x
    call xam
    fxch                            ; x y
    jc   pw_real                    ; y infinite
    call xam
    jc   pw_ovf                     ; x infinite or NaN
    xor  cx, cx                     ; 1: x < 0 and y odd
    call tst0
    je   pw_zero
    jae  pw_big_abs
    fld  st(1)
    fmul f_half
    fld  st(0)
    frndint
    fcompp
    fstsw f_sw
    fwait
    mov  ax, f_sw
    sahf
    je   pw_big_even
    inc  cx
pw_big_even:
    fabs
pw_big_abs:
    fyl2x                           ; y log2 |x|
    call exp2_chk
    call xam
    jc   pw_ovf
    jcxz pw_done
    fchs
    jmp  pw_done
pw_real:
    ; ST0 = x, ST1 = y: e^(y ln x) (x > 0)
    call xam
    jc   pw_bad
    call tst0
    je   pw_zero
    jb   pw_bad
    fyl2x                           ; y log2 x
    call exp2_chk
    jmp  pw_done
pw_zero:
    ; 0 ^ y: 0 for y > 0, else Illegal function call
    fxch
    call tst0
    fstp st(0)
    jbe  pw_bad
pw_done:
    mov  sp, bp
    pop  bp
    ret
pw_bad:
    jmp  illfn
pw_ovf:
    jmp  ovf

; ---------------------------------------------------------------------
; CURRENCY on the CPU stack

; __aFcyld: pushes the 8 bytes at DS:BX; __aFcylde: at ES:BX
PUBLIC __aFcyld, __aFcylde, __cyld
__cyld LABEL FAR
__aFcyld PROC FAR
    pop  cx
    pop  dx
    push word ptr [bx+6]
    push word ptr [bx+4]
    push word ptr [bx+2]
    push word ptr [bx]
    push dx
    push cx
    ret
__aFcyld ENDP
__aFcylde PROC FAR
    pop  cx
    pop  dx
    push word ptr es:[bx+6]
    push word ptr es:[bx+4]
    push word ptr es:[bx+2]
    push word ptr es:[bx]
    push dx
    push cx
    ret
__aFcylde ENDP

; __aFcyst: pops them into DS:BX; __aFcyste: into ES:BX
PUBLIC __aFcyst, __aFcyste
__aFcyst PROC FAR
    pop  cx
    pop  dx
    pop  word ptr [bx]
    pop  word ptr [bx+2]
    pop  word ptr [bx+4]
    pop  word ptr [bx+6]
    push dx
    push cx
    ret
__aFcyst ENDP
__aFcyste PROC FAR
    pop  cx
    pop  dx
    pop  word ptr es:[bx]
    pop  word ptr es:[bx+2]
    pop  word ptr es:[bx+4]
    pop  word ptr es:[bx+6]
    push dx
    push cx
    ret
__aFcyste ENDP

; a b -> a + b (b on top)
PUBLIC __aFcyadd, __aFcysub, __aFcymul
__aFcyadd PROC FAR
    push bp
    mov  bp, sp
    mov  ax, [bp+6]
    add  [bp+14], ax
    mov  ax, [bp+8]
    adc  [bp+16], ax
    mov  ax, [bp+10]
    adc  [bp+18], ax
    mov  ax, [bp+12]
    adc  [bp+20], ax
    jo   cy_ovf
    pop  bp
    ret  8
__aFcyadd ENDP
__aFcysub PROC FAR
    push bp
    mov  bp, sp
    mov  ax, [bp+6]
    sub  [bp+14], ax
    mov  ax, [bp+8]
    sbb  [bp+16], ax
    mov  ax, [bp+10]
    sbb  [bp+18], ax
    mov  ax, [bp+12]
    sbb  [bp+20], ax
    jo   cy_ovf
    pop  bp
    ret  8
__aFcysub ENDP
cy_ovf:
    jmp  ovf
; a * b / 10000, rounded to even (cy_mul in C)
__aFcymul PROC FAR
    push bp
    mov  bp, sp
    lea  ax, [bp+14]
    lea  dx, [bp+6]
    call cy_mul                     ; cy_mul(a, b): a = a * b
    pop  bp
    ret  8
__aFcymul ENDP

; -a, |a| in place
PUBLIC __aFcychs, __aFcyabs
__aFcyabs PROC FAR
    push bp
    mov  bp, sp
    test byte ptr [bp+13], 80h
    jnz  chs
    pop  bp
    ret
__aFcyabs ENDP
__aFcychs PROC FAR
    push bp
    mov  bp, sp
chs:
    xor  ax, ax
    xor  bx, bx
    xor  cx, cx
    xor  dx, dx
    sub  ax, [bp+6]
    sbb  bx, [bp+8]
    sbb  cx, [bp+10]
    sbb  dx, [bp+12]
    jo   cy_ovf
    mov  [bp+6], ax
    mov  [bp+8], bx
    mov  [bp+10], cx
    mov  [bp+12], dx
    pop  bp
    ret
__aFcychs ENDP

; B$CPCY: compares a with b (on top), pops both; signed flags
PUBLIC B$CPCY
B$CPCY PROC FAR
    push bp
    mov  bp, sp
    mov  ax, [bp+20]
    cmp  ax, [bp+12]
    jne  cp_hi
    mov  ax, [bp+18]
    cmp  ax, [bp+10]
    jne  cp_lo
    mov  ax, [bp+16]
    cmp  ax, [bp+8]
    jne  cp_lo
    mov  ax, [bp+14]
    cmp  ax, [bp+6]
    jne  cp_lo
    xor  ax, ax
    jmp  cp_set
cp_hi:
    mov  ax, -1
    jl   cp_set
    mov  ax, 1
    jmp  cp_set
cp_lo:
    mov  ax, -1
    jb   cp_set
    mov  ax, 1
cp_set:
    pop  bp
    cmp  ax, 0
    ret  16
B$CPCY ENDP

; B$CYFP: ST0 -> CURRENCY pushed
PUBLIC B$CYFP, B$FPCY
B$CYFP PROC FAR
    pop  cx
    pop  dx
    sub  sp, 8
    push di
    mov  di, sp
    add  di, 2
    fmul f_10000
    call to_cy                      ; too large: 8000...0, no error
    pop  di
    push dx
    push cx
    ret
B$CYFP ENDP
; B$FPCY: the CURRENCY on top -> ST0
B$FPCY PROC FAR
    push bp
    mov  bp, sp
    fild qword ptr [bp+6]
    fdiv f_10000
    pop  bp
    ret  8
B$FPCY ENDP

; B$CYI2: AX -> CURRENCY pushed; B$CYI4: DX:AX
PUBLIC B$CYI2, B$CYI4
B$CYI2 PROC FAR
    cwd
B$CYI2 ENDP
B$CYI4 PROC FAR
    mov  word ptr f_q, ax
    mov  word ptr f_q+2, dx
    fild dword ptr f_q
    pop  cx
    pop  dx
    sub  sp, 8
    push di
    mov  di, sp
    add  di, 2
    fmul f_10000
    call to_cy
    pop  di
    push dx
    push cx
    ret
B$CYI4 ENDP

; B$I2CY: the CURRENCY on top -> AX (rounded to even); B$I4CY: DX:AX
PUBLIC B$I2CY, B$I4CY
B$I2CY PROC FAR
    push bp
    mov  bp, sp
    fild qword ptr [bp+6]
    fdiv f_10000
    pop  bp
    fistp word ptr f_tmp
    fwait
    mov  ax, f_tmp
    ret  8
B$I2CY ENDP
B$I4CY PROC FAR
    push bp
    mov  bp, sp
    fild qword ptr [bp+6]
    fdiv f_10000
    pop  bp
    fistp dword ptr f_q
    fwait
    mov  ax, word ptr f_q
    mov  dx, word ptr f_q+2
    ret  8
B$I4CY ENDP

; INT, FIX, SGN of the CURRENCY on top, in place
PUBLIC B$INTC, B$FIXC, B$SGCY
B$INTC PROC FAR
    mov  ax, 0400h
    jmp  cy_round
B$INTC ENDP
B$FIXC PROC FAR
    mov  ax, 0C00h
cy_round:
    push bp
    mov  bp, sp
    push di
    fild qword ptr [bp+6]
    fdiv f_10000
    call setround
    frndint
    call oldround
    fmul f_10000
    lea  di, [bp+6]
    call to_cy
    pop  di
    pop  bp
    ret
B$FIXC ENDP
B$SGCY PROC FAR
    push bp
    mov  bp, sp
    mov  ax, [bp+12]
    or   ax, [bp+10]
    or   ax, [bp+8]
    or   ax, [bp+6]
    jz   sgc_set                    ; 0
    mov  ax, 10000
    xor  dx, dx
    test byte ptr [bp+13], 80h
    jz   sgc_pos
    neg  ax
    dec  dx
sgc_pos:
    mov  [bp+6], ax
    mov  [bp+8], dx
    mov  [bp+10], dx
    mov  [bp+12], dx
sgc_set:
    pop  bp
    ret
B$SGCY ENDP

B16_TEXT ENDS
END
