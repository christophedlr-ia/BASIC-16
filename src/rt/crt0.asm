; BASIC-16 runtime: start-up and the entry points that need assembly
; (frames, register arguments, flag results, variable argument counts).
;
; The BASIC modules come first in the link: their segments set the order
; of the classes (BC_CODE, BLANK, BC_DATA, BC_VARS, BC_SEGS). The runtime's
; code is in class BC_CODE too, so that DGROUP stays together: BC's
; segments, then BC_SAB (here: the start of the module list), the BC_SA
; segments of the modules (a far pointer to each module header), BC_SAE
; (the end of the list), the runtime's data and the stack. As in QBX's
; runtime, the module asks for the DOSSEG order, so that LINK defines
; _edata and _end. The string
; space follows the stack, up to the end of the 64 KB of DGROUP.

.8086
DOSSEG                              ; DOSSEG order: LINK defines _edata, _end

DGROUP GROUP BC_SAB, BC_SA, BC_SAE, _DATA, _BSS, STACK

BC_SAB SEGMENT WORD PUBLIC 'BC_SEGS'
sa_begin LABEL WORD
BC_SAB ENDS
BC_SA SEGMENT WORD PUBLIC 'BC_SEGS'
BC_SA ENDS
BC_SAE SEGMENT WORD PUBLIC 'BC_SEGS'
sa_end LABEL WORD
BC_SAE ENDS

_DATA SEGMENT WORD PUBLIC 'DATA'
; data that BC's objects refer to (they pull runtime parts into a link)
PUBLIC sa_begin, sa_end, stack_begin
PUBLIC B$DEVUSED                    ; (QBX's drivers: nothing to pull here)
B$DEVUSED EQU 0
PUBLIC B$CGAUSED, B$HRCUSED, B$EGAUSED, B$VGAUSED, B$GRPUSED
B$CGAUSED EQU 0
B$HRCUSED EQU 0
B$EGAUSED EQU 0
B$VGAUSED EQU 0
B$GRPUSED EQU 0
PUBLIC $AC, $DAC, b$seg, b$EVTFLG, B$mpsbps
$AC      DW 4 DUP (0)
$DAC     DW 4 DUP (0)
b$seg    DW 0
b$EVTFLG DW 0
B$mpsbps DW 0
PUBLIC ev_level, ev_back, ev_left, rt_top, rt_psp, rt_first, rt_errcs, rt_errip, rt_errsp, rt_frame, rt_csp
rt_top   DW 0           ; end of the stack, start of the string space
rt_psp   DW 0           ; PSP segment
rt_first DW 0           ; code segment of the main module
rt_errcs DW 0           ; address of a fault (INT 0, INT 4), else 0
rt_errip DW 0
rt_errsp DW 0           ; SP of the faulting code
rt_frame DW 0           ; BP of the current procedure frame
rt_csp   DW 0           ; rt_caller: SP of the BASIC code at its call
rt_ret   DW 0, 0        ; return address of a frame routine
ev_level DW 0           ; procedures left by RETURN label from an event
                        ; handler: CLEAR fails, as with QBX
ev_back  DW 0, 0        ; evrun.asm: RETURN from an event handler
ev_left  DW 0, 0        ; the same with RETURN label
rt_unwbp DW 0           ; rt_cleanup: the frame, and SP to come back
rt_unwsp DW 0
rt_back  DW 0, 0        ; return address of CLEAR, STACK
old_int0 DW 0, 0
old_int4 DW 0, 0
far_msg  DB 'Far strings (/FS) need the QBX run-time library', 13, 10, '$'
_DATA ENDS

_BSS SEGMENT WORD PUBLIC 'BSS'
_BSS ENDS

STACK SEGMENT PARA STACK 'STACK'
stack_begin LABEL BYTE
    DB 3072 DUP (?)                 ; as QBX's runtime
stack_top LABEL WORD
STACK ENDS

B16_TEXT SEGMENT WORD PUBLIC 'BC_CODE'
ASSUME CS:B16_TEXT, DS:DGROUP, SS:DGROUP

EXTRN _edata:BYTE, _end:BYTE        ; start of class BSS, of class STACK
EXTRN rt_init:FAR, rt_exit:FAR, rt_error:FAR
EXTRN str_swap:FAR, str_cmp:FAR, arr_dim:FAR, scr_args:FAR
EXTRN fp_init:FAR, fp_term:FAR, rt_end_check:FAR

start:
    mov  ax, DGROUP
    mov  dx, es                     ; the PSP
    cli
    mov  ss, ax
    mov  sp, OFFSET DGROUP:stack_top
    sti
    mov  ds, ax
    mov  es, ax
    ; clear the BSS class and the stack (not stored in the .EXE)
    mov  di, OFFSET DGROUP:_edata
    mov  cx, OFFSET DGROUP:stack_top
    sub  cx, di
    xor  al, al
    cld
    rep  stosb
    mov  rt_psp, dx
    mov  rt_top, OFFSET DGROUP:stack_top
    ; keep the PSP, the program and 64 KB of DGROUP; give the rest back
    ; to DOS for the far heap
    mov  es, dx
    mov  bx, ds
    sub  bx, dx
    add  bx, 1000h
    mov  ah, 4Ah
    int  21h
    jnc  sized
    mov  ah, 4Ah                    ; BX = the most there is
    int  21h
sized:
    ; string space: from the end of the stack to the end of DGROUP
    mov  ax, es                     ; PSP + BX paragraphs = end of memory
    add  ax, bx
    mov  cx, ds
    sub  ax, cx                     ; paragraphs of DGROUP available
    mov  cx, 0FFF0h
    cmp  ax, 0FFFh
    jae  full
    mov  cl, 4
    shl  ax, cl
    mov  cx, ax
full:
    ; far strings (BC /Fs: flag 200h in a module's header) are not supported
    mov  bx, OFFSET DGROUP:sa_begin
next_module:
    cmp  bx, OFFSET DGROUP:sa_end
    jae  near_strings
    les  si, [bx]
    add  bx, 4
    test WORD PTR es:[si+2Eh], 200h
    jz   next_module
    mov  dx, OFFSET DGROUP:far_msg
    mov  ah, 9
    int  21h
    mov  ax, 4CFFh
    int  21h
near_strings:
    push ds
    pop  es
    ; divide overflow (INT 0): "Division by zero"
    push es
    mov  ax, 3500h
    int  21h
    mov  old_int0, bx
    mov  old_int0+2, es
    mov  ax, 3504h                  ; INTO, in BC's code with /D: "Overflow"
    int  21h
    mov  old_int4, bx
    mov  old_int4+2, es
    pop  es
    push ds
    push cs
    pop  ds
    mov  dx, OFFSET int0
    mov  ax, 2500h
    int  21h
    mov  dx, OFFSET int4
    mov  ax, 2504h
    int  21h
    pop  ds
    call fp_init                    ; coprocessor, INT 34h-3Dh
    mov  ax, OFFSET DGROUP:stack_top
    push ax                         ; rt_init(lo, hi)
    push cx
    call rt_init
    ; run the module level of the main module (the first one linked)
    mov  bx, OFFSET DGROUP:sa_begin
    cmp  bx, OFFSET DGROUP:sa_end
    jae  no_module
    les  bx, [bx]
    mov  rt_first, es
    call main_frame
    mov  ax, 30h
    push es
    push ax
    retf
no_module:
    xor  ax, ax
    push ax
    call rt_exit

; The frame of the module level, at the top of the stack (SP = the top on
; entry, before the call): the same as B$ENRA's. ES = the main module
main_frame:
    pop  ax
    mov  rt_ret, ax
    mov  bp, sp
    mov  cx, es:[22h]               ; its temporaries
    xor  ax, ax
    push ax
    push si
    push di
    push cx
    push ax
    push ax
    push ax
    push ax
    push ax
    sub  sp, cx
    mov  rt_frame, bp
    mov  di, sp
    push es
    push ss
    pop  es
    shr  cx, 1
    rep  stosw
    pop  es
    jmp  WORD PTR rt_ret

; CLEAR (B$SCLR(stack size, 1 if given)), RUN line (B$RUNL): the variables
; are cleared, the files closed, and the module level goes on with a new
; stack
EXTRN sys_clear:FAR, sys_stack:FAR, sys_restart:FAR
PUBLIC B$SCLR, B$RUNL, B$SSTK, B$RUN1
B$SCLR PROC FAR
    push bp
    mov  bp, sp
    push WORD PTR [bp+8]
    push WORD PTR [bp+6]
    call sys_clear
    pop  bp
    pop  rt_back
    pop  rt_back+2
clear_go:
    cli
    mov  sp, rt_top
    sti
    mov  es, rt_first
    call main_frame
    jmp  DWORD PTR rt_back
B$SCLR ENDP
B$RUNL PROC FAR
    xor  ax, ax
    mov  ev_level, ax
    push ax
    push ax
    call sys_clear
    pop  rt_back
    pop  rt_back+2
    jmp  clear_go
B$RUNL ENDP

; STACK n (a LONG, then 1): sys_stack moves the string space and gives the
; distance the stack moves by (AX)
B$SSTK PROC FAR
    push bp
    mov  bp, sp
    push WORD PTR [bp+10]
    push WORD PTR [bp+8]
    call sys_stack
    pop  bp
    pop  rt_back
    pop  rt_back+2
    add  sp, 6
    or   ax, ax
    jz   st_done
    ; move [sp, top) up by AX, or down when negative
    push si
    push di
    push es
    mov  bx, sp
    push ds
    pop  es
    mov  cx, rt_top                 ; the new top
    mov  si, cx
    sub  si, ax                     ; the old one
    mov  dx, si
    sub  dx, bx                     ; bytes
    mov  di, cx
    cli
    js   st_down
    or   ax, ax
    js   st_down
    dec  si
    dec  di
    mov  cx, dx
    std
    rep  movsb
    cld
    jmp  st_moved
st_down:
    mov  si, bx
    mov  di, bx
    add  di, ax
    mov  cx, dx
    cld
    rep  movsb
st_moved:
    add  sp, ax
    sti
    add  rt_frame, ax
    add  bp, ax
    pop  es
    pop  di
    pop  si
st_done:
    jmp  DWORD PTR rt_back
B$SSTK ENDP

; RUN: the program from its start
B$RUN1 PROC FAR
    call sys_restart
    mov  es, rt_psp
    jmp  start
B$RUN1 ENDP

; INT 4: INTO with the overflow flag set; as after a call, the address is
; the one after it
int4:
    push bp
    mov  bp, sp
    mov  bx, 6                      ; Overflow
    jmp  SHORT fault
; INT 0: divide overflow
int0:
    push bp
    mov  bp, sp
    mov  bx, 11                     ; Division by zero
fault:
    mov  ax, DGROUP
    mov  ds, ax
    mov  ax, [bp+2]
    mov  rt_errip, ax
    mov  ax, [bp+4]
    mov  rt_errcs, ax
    lea  ax, [bp+8]
    mov  rt_errsp, ax
    sti
    push bx
    call rt_error

; void rt_restore(void): puts INT 0 and INT 4 back (at exit)
PUBLIC rt_restore
rt_restore PROC FAR
    call fp_term
    push ds
    mov  dx, old_int0
    mov  ds, old_int0+2
    mov  ax, 2500h
    int  21h
    pop  ds
    push ds
    mov  dx, old_int4
    mov  ds, old_int4+2
    mov  ax, 2504h
    int  21h
    pop  ds
    ret
rt_restore ENDP

; AX = rt_caller(), DX = its IP: the CS:IP of the BASIC code that called
; the runtime (or of a fault), and rt_csp = the SP of that code. The chain
; of BP frames is followed (a far frame has an odd saved BP) up to a far
; return address into a module's code that follows a far call (9Ah) into
; the runtime's segment. An assembly routine without a frame breaks the
; chain, which then goes straight to the BASIC frame: the stack is searched
; from the last frame seen. (Searching all of it could find an old address
; in a local variable that is not set yet.)
PUBLIC rt_caller, rt_caller_ip
rt_caller PROC FAR
    cmp  rt_errcs, 0
    je   cl_scan
    mov  ax, rt_errsp
    mov  rt_csp, ax
    mov  ax, rt_errcs
    mov  dx, rt_errip
    ret
cl_scan:
    push si
    push di
    push es
    mov  si, sp
    add  si, 10
    mov  di, bp
cl_frame:
    cmp  di, si
    jb   cl_next                    ; not a frame above the last one
    cmp  di, rt_frame
    jae  cl_next
    test WORD PTR [di], 1
    jz   cl_near
    lea  si, [di+2]
    mov  di, [di]
    and  di, 0FFFEh
    push di
    call is_call
    pop  di
    je   cl_done
    add  si, 4
    jmp  cl_frame
cl_near:
    lea  si, [di+2]                 ; (an assembly routine may have a far
    push di                         ; frame with an even BP)
    call is_call
    pop  di
    je   cl_done
    lea  si, [di+4]
    mov  di, [di]
    jmp  cl_frame
cl_next:
    mov  ax, rt_top
    sub  ax, 4
    cmp  si, ax
    ja   cl_lost
    call is_call
    je   cl_done
cl_skip:
    add  si, 2
    jmp  cl_next
cl_lost:
    mov  ax, rt_first
    xor  dx, dx
    mov  rt_csp, 0
cl_done:
    pop  es
    pop  di
    pop  si
    ret
rt_caller ENDP
; ZF set if the far address at SI is in a module's code, after a far call
; into the runtime: then AX:DX = it, rt_csp = SI + 4
is_call:
    mov  ax, [si+2]
    call is_module
    jne  ic_no
    mov  dx, [si]
    cmp  dx, 5
    jb   ic_not
    mov  es, ax
    mov  di, dx
    cmp  BYTE PTR es:[di-5], 9Ah
    je   ic_far
    cmp  BYTE PTR es:[di-5], 0CCh   ; the call starts a statement, and
    jne  ic_no                      ; DBG16 has put a breakpoint there
ic_far:
    mov  bx, cs
    cmp  es:[di-2], bx
    jne  ic_no
    lea  bx, [si+4]
    mov  rt_csp, bx
    cmp  ax, ax
ic_no:
    ret
ic_not:
    or   sp, sp                     ; ZF clear
    ret
; ZF set if AX is the code segment of a module (in the BC_SA list)
is_module:
    push bx
    mov  bx, OFFSET DGROUP:sa_begin
im_next:
    cmp  bx, OFFSET DGROUP:sa_end
    jae  im_no
    cmp  ax, [bx+2]
    je   im_yes
    add  bx, 4
    jmp  im_next
im_no:
    or   bx, bx                     ; not zero: ZF clear
im_yes:
    pop  bx
    ret
rt_caller_ip PROC FAR
    call rt_caller
    mov  ax, dx
    ret
rt_caller_ip ENDP

; rt_jump(bp [AX], sp [BX], ip [CX], cs [DX]): goes on with the BASIC code
; at CS:IP in the frame BP (error handlers, RESUME)
PUBLIC rt_jump
rt_jump PROC FAR
    mov  rt_frame, ax
    mov  rt_errcs, 0
    DB   0DBh, 0E3h                 ; fninit: drop the coprocessor's stack
    cli
    mov  sp, bx
    sti
    mov  bp, ax
    push dx
    push cx
    ret
rt_jump ENDP

; rt_cleanup(frame [AX], ip [BX], cs [DX]): runs the end of a procedure that
; an error leaves, up to its B$EXSA, which comes back here
PUBLIC rt_cleanup, rt_unwbp, rt_unwsp
rt_cleanup PROC FAR
    push bp
    push si
    push di
    push rt_frame
    push rt_unwbp
    push rt_unwsp                   ; (err.c reads these two)
    mov  rt_unwsp, sp
    mov  rt_unwbp, ax
    mov  rt_frame, ax
    mov  bp, ax
    DB   0DBh, 0E3h                 ; fninit
    push dx
    push bx
    ret
unwound LABEL NEAR
    mov  sp, rt_unwsp
    pop  rt_unwsp
    pop  rt_unwbp
    pop  rt_frame
    pop  di
    pop  si
    pop  bp
    ret
rt_cleanup ENDP

; ---------------------------------------------------------------------
; Procedure frames. Below BP: [bp-2] the previous frame, [bp-4] SI,
; [bp-6] DI, [bp-8] the size of the locals, [bp-0Ah..-12h] 0 (error and
; GOSUB state); the locals follow, cleared (not for a STATIC procedure).

PUBLIC B$ENRA, B$ENSA, B$ENFA, B$EXSA, B$EXFA, B$EXCY
PUBLIC B$ENRD, B$ENSD               ; BC /D: the same frames
; DEF FN: the frame of a procedure without locals
B$ENFA PROC FAR
    xor  cx, cx
B$ENFA ENDP
B$ENRD LABEL FAR
B$ENRA PROC FAR
    pop  rt_ret
    pop  rt_ret+2
    xor  ax, ax
    push bp
    mov  bp, sp
    push rt_frame
    push si
    push di
    push cx
    push ax
    push ax
    push ax
    push ax
    push ax
    sub  sp, cx
    mov  rt_frame, bp
    mov  di, sp
    push es
    push ds
    pop  es
    shr  cx, 1
    rep  stosw
    pop  es
    jmp  DWORD PTR rt_ret
B$ENRA ENDP

B$ENSD LABEL FAR
B$ENSA PROC FAR
    pop  rt_ret
    pop  rt_ret+2
    xor  ax, ax
    push bp
    mov  bp, sp
    push rt_frame
    push si
    push di
    push cx
    push ax
    push ax
    push ax
    push ax
    push ax
    sub  sp, cx
    mov  rt_frame, bp
    jmp  DWORD PTR rt_ret
B$ENSA ENDP

; keeps AX and DX (the result)
B$EXSA PROC FAR
    cmp  bp, rt_unwbp
    je   unwound
    pop  rt_ret
    pop  rt_ret+2
    lea  sp, [bp-6]
    pop  di
    pop  si
    pop  rt_frame
    pop  bp
    jmp  DWORD PTR rt_ret
B$EXSA ENDP

; leaves the DEF FN itself: a far return to its caller
B$EXFA PROC FAR
    lea  sp, [bp-2]
    pop  rt_frame
    pop  bp
    ret
B$EXFA ENDP

; the same for a CURRENCY DEF FN: its result, on the stack, is left on the
; stack of the caller
B$EXCY PROC FAR
    add  sp, 4
    pop  $AC
    pop  $AC+2
    pop  $AC+4
    pop  $AC+6
    lea  sp, [bp-2]
    pop  rt_frame
    pop  bp
    pop  cx
    pop  dx
    push $AC+6
    push $AC+4
    push $AC+2
    push $AC
    push dx
    push cx
    ret
B$EXCY ENDP

; ---------------------------------------------------------------------
; End of the program

PUBLIC B$CENP, B$CEND, B$CENC
B$CENP PROC FAR
    call rt_end_check               ; "No RESUME" in an error handler
B$CEND LABEL FAR
    xor  ax, ax
    push ax
    call rt_exit
B$CENP ENDP

; END n
B$CENC PROC FAR
    push bp
    mov  bp, sp
    push WORD PTR [bp+6]
    call rt_exit
B$CENC ENDP

; ---------------------------------------------------------------------
; ON n GOTO / GOSUB: BX = n; the code goes on with a table: a count byte,
; then the label offsets (words). Out of range: after the table.

PUBLIC B$OGTA, B$OGSA
; AX = n, BX = the table, ES = the code: DX = after the table, AX = the
; label, CF set when n is out of range
on_table:
    xchg ax, bx
    mov  cl, es:[bx]
    xor  ch, ch
    mov  dx, cx
    shl  dx, 1
    inc  dx
    add  dx, bx
    dec  ax
    cmp  ax, cx
    jae  on_out
    shl  ax, 1
    add  bx, ax
    mov  ax, es:[bx+1]
    clc
    ret
on_out:
    stc
    ret

B$OGTA PROC FAR
    pop  ax                         ; the table
    pop  es                         ; the code segment
    call on_table
    jc   ogta_out
    push es
    push ax
    ret
ogta_out:
    push es
    push dx
    ret
B$OGTA ENDP

B$OGSA PROC FAR
    pop  ax
    pop  es
    call on_table
    jc   ogta_out
    push dx                         ; the near return address of GOSUB
    mov  bx, rt_frame
    inc  WORD PTR [bx-0Ah]          ; GOSUBs of the frame
    push es
    push ax
    ret
B$OGSA ENDP

; ---------------------------------------------------------------------
; GOSUB / RETURN with /E, /X, /V, /W: the frame counts its GOSUBs at
; [bp-0Ah], so that an error handler and RESUME know the stack

PUBLIC B$GOSA, B$RETA, B$RELA
; GOSUB: AX = the label
B$GOSA PROC FAR
    pop  cx
    pop  dx
    push cx                         ; RETURN comes back here
    mov  bx, rt_frame
    inc  WORD PTR [bx-0Ah]
    push dx
    push ax
    ret
B$GOSA ENDP
; RETURN
B$RETA PROC FAR
    mov  bx, rt_frame
    cmp  WORD PTR [bx-0Ah], 0
    je   no_gosub
    dec  WORD PTR [bx-0Ah]
    pop  ax
    pop  dx
    pop  ax                         ; GOSUB's return address
    or   ax, ax
    jz   ev_return                  ; an event handler's (evrun.asm)
    push dx
    push ax
    ret
ev_return:
    jmp  DWORD PTR ev_back
no_gosub:
    mov  ax, 3                      ; RETURN without GOSUB
    push ax
    call rt_error
B$RETA ENDP
; RETURN label: drops the GOSUB's return address (the code then jumps)
B$RELA PROC FAR
    mov  bx, rt_frame
    cmp  WORD PTR [bx-0Ah], 0
    je   no_gosub
    dec  WORD PTR [bx-0Ah]
    pop  ax
    pop  dx
    pop  cx
    jcxz ev_label
    push dx
    push ax
    ret
ev_label:
    jmp  DWORD PTR ev_left
B$RELA ENDP


; ---------------------------------------------------------------------
; SWAP a$, b$: DI = a, SI = b

PUBLIC B$SWSD
B$SWSD PROC FAR
    inc  bp
    push bp
    mov  bp, sp
    push di
    push si
    call str_swap
    pop  bp
    dec  bp
    ret
B$SWSD ENDP

; ---------------------------------------------------------------------
; Results in the flags. a < b: CMP 0,1; a = b: CMP 0,0; a > b: CMP 1,0,
; right for signed and unsigned jumps alike.

cmp_flags:                          ; AX = -1, 0 or 1
    xor  bx, bx
    xor  cx, cx
    or   ax, ax
    jz   cf_set
    js   cf_less
    inc  bx
    jmp  cf_set
cf_less:
    inc  cx
cf_set:
    cmp  bx, cx
    ret

; B$SCMP(a, b): strings, unsigned
PUBLIC B$SCMP
B$SCMP PROC FAR
    inc  bp
    push bp
    mov  bp, sp
    push WORD PTR [bp+8]
    push WORD PTR [bp+6]
    call str_cmp
    pop  bp
    dec  bp
    call cmp_flags
    ret  4
B$SCMP ENDP

; B$CPI4(a, b): longs, signed
PUBLIC B$CPI4
B$CPI4 PROC FAR
    push bp
    mov  bp, sp
    mov  ax, [bp+12]                ; a high
    cmp  ax, [bp+8]                 ; b high
    jl   cp_less
    jg   cp_more
    mov  ax, [bp+10]
    cmp  ax, [bp+6]
    jb   cp_less
    ja   cp_more
    xor  ax, ax
    jmp  cp_done
cp_less:
    mov  ax, -1
    jmp  cp_done
cp_more:
    mov  ax, 1
cp_done:
    call cmp_flags
    pop  bp
    ret  8
B$CPI4 ENDP

; ---------------------------------------------------------------------
; Variable argument counts

; B$DDIM / B$RDIM / B$RDMP: per dimension lower, upper; element size;
; dimensions + flags << 8; descriptor. arr_dim(args, mode)
PUBLIC B$DDIM, B$RDIM, B$RDMP
B$DDIM PROC FAR
    xor  ax, ax
    jmp  SHORT dim_common
B$DDIM ENDP
B$RDIM PROC FAR
    mov  ax, 1
    jmp  SHORT dim_common
B$RDIM ENDP
B$RDMP PROC FAR
    mov  ax, 2
dim_common:
    inc  bp
    push bp
    mov  bp, sp
    lea  bx, [bp+6]
    push bx
    push ax
    call arr_dim
    mov  cl, [bp+8]                 ; dimensions
    xor  ch, ch
    shl  cx, 1
    shl  cx, 1
    add  cx, 6                      ; bytes of arguments
    pop  bp
    dec  bp
    pop  ax                         ; the return address
    pop  dx
    add  sp, cx
    push dx
    push ax
    ret
B$RDMP ENDP

; B$LOCT / B$COLR: per argument 0, or 1 and its value; then the count of
; words. scr_xxx(args) with args at the count.
PUBLIC B$LOCT, B$COLR
B$LOCT PROC FAR
    xor  ax, ax
    jmp  SHORT scr_common
B$LOCT ENDP
B$COLR PROC FAR
    mov  ax, 1
scr_common:
    inc  bp
    push bp
    mov  bp, sp
    lea  bx, [bp+6]
    push bx
    push ax
    call scr_args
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
B$COLR ENDP

; ---------------------------------------------------------------------
; Open Watcom's long arithmetic helpers (the runtime is built without its
; C library): DX:AX op CX:BX

PUBLIC __U4M, __I4M, __U4D, __I4D
__U4M PROC FAR
__I4M LABEL FAR
    push si
    mov  si, ax                     ; a low
    xchg ax, dx                     ; AX = a high
    mul  bx                         ; a high * b low
    xchg ax, cx                     ; CX = that, AX = b high
    mul  si                         ; b high * a low
    add  cx, ax
    mov  ax, si
    mul  bx                         ; a low * b low
    add  dx, cx
    pop  si
    ret
__U4M ENDP

; unsigned DX:AX / CX:BX: quotient DX:AX, remainder CX:BX
__U4D PROC FAR
    push si
    push di
    push bp
    or   cx, cx
    jnz  u4d_big
    ; divisor < 65536: two divisions
    mov  si, ax
    mov  ax, dx
    xor  dx, dx
    div  bx
    mov  di, ax                     ; quotient high
    mov  ax, si
    div  bx
    mov  bx, dx                     ; remainder
    mov  dx, di
    xor  cx, cx
    jmp  u4d_done
u4d_big:
    ; shift-subtract, 32 steps: quotient in DX:AX, remainder in DI:SI
    xor  si, si
    xor  di, di
    mov  bp, 32
u4d_step:
    shl  ax, 1
    rcl  dx, 1
    rcl  si, 1
    rcl  di, 1
    cmp  di, cx
    jb   u4d_skip
    ja   u4d_sub
    cmp  si, bx
    jb   u4d_skip
u4d_sub:
    sub  si, bx
    sbb  di, cx
    inc  ax
u4d_skip:
    dec  bp
    jnz  u4d_step
    mov  bx, si
    mov  cx, di
u4d_done:
    pop  bp
    pop  di
    pop  si
    ret
__U4D ENDP

; signed: the quotient has the sign of a xor b, the remainder that of a
__I4D PROC FAR
    push si
    xor  si, si
    or   dx, dx
    jns  i4d_apos
    neg  dx
    neg  ax
    sbb  dx, 0
    or   si, 3                      ; negate both
i4d_apos:
    or   cx, cx
    jns  i4d_bpos
    neg  cx
    neg  bx
    sbb  cx, 0
    xor  si, 1                      ; negate the quotient
i4d_bpos:
    call __U4D
    test si, 1
    jz   i4d_q
    neg  dx
    neg  ax
    sbb  dx, 0
i4d_q:
    test si, 2
    jz   i4d_r
    neg  cx
    neg  bx
    sbb  cx, 0
i4d_r:
    pop  si
    ret
__I4D ENDP

B16_TEXT ENDS
END start
