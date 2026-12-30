; DBG16: goes from the debugger to the program and back.
;
; t_go() runs the program with the registers of t_regs, and comes back like
; an ordinary function when it stops: INT 3 (a breakpoint), INT 1 (one
; instruction done, when the trap flag was set) or its end. No DOS call is
; made here: most breakpoints of a step are passed without the debugger
; "entering" DOS (target.cpp).

.8086
DGROUP GROUP _DATA

EV_INT3  EQU 1
EV_INT1  EQU 2
EV_EXIT  EQU 3
EV_RETRY EQU 4

_DATA SEGMENT WORD PUBLIC 'DATA'
PUBLIC _t_regs, _t_running, _t_brk, _t_armed, _t_detached, _t_old1b, _t_psp
_t_regs  LABEL WORD
r_ax DW 0
r_bx DW 0
r_cx DW 0
r_dx DW 0
r_si DW 0
r_di DW 0
r_bp DW 0
r_sp DW 0
r_ds DW 0
r_es DW 0
r_ss DW 0
r_cs DW 0
r_ip DW 0
r_fl DW 0
_t_running  DW 0        ; the program is running
_t_brk      DW 0        ; Ctrl+Break
_t_armed    DW 0        ; ... and t_arm was called for it
_t_detached DW 0        ; Ctrl+Break is not for the debugger
_t_old1b    DW 0, 0
_t_psp      DW 0        ; the debugger's own
own_sp  DW 0
own_ss  DW 0
isr_sp  DW 0
isr_ss  DW 0
event   DW 0
_DATA ENDS

TRAP_TEXT SEGMENT WORD PUBLIC 'CODE'
ASSUME CS:TRAP_TEXT, DS:DGROUP
EXTRN _t_arm:FAR

; int __cdecl t_go(void)
PUBLIC _t_go
_t_go PROC FAR
    push bp
    push si
    push di
    push ds
    push es
    pushf
    mov  ax, DGROUP
    mov  ds, ax
    cli
    cmp  _t_brk, 0                  ; Ctrl+Break before we were here
    je   go_on
    cmp  _t_armed, 0
    jne  go_on
    mov  ax, EV_RETRY
    jmp  back
go_on:
    mov  own_sp, sp
    mov  own_ss, ss
    ; at the end of the program, DOS takes the registers of our last call
    ; from the stack kept at PSP:2Eh, and puts the address to go to there:
    ; give it a place of its own
    mov  ax, 0202h
    push ax
    xor  ax, ax
    mov  cx, 11
go_fill:
    push ax
    loop go_fill
    mov  es, _t_psp
    mov  es:[2Eh], sp
    mov  es:[30h], ss
    mov  _t_running, 1
    mov  ss, r_ss
    mov  sp, r_sp
    push r_fl
    push r_cs
    push r_ip
    push r_ds
    mov  ax, r_ax
    mov  bx, r_bx
    mov  cx, r_cx
    mov  dx, r_dx
    mov  si, r_si
    mov  di, r_di
    mov  bp, r_bp
    mov  es, r_es
    pop  ds
    iret
_t_go ENDP

; (interrupts are off)
PUBLIC _t_int3, _t_int1, _t_end
_t_int3:
    push ds
    push ax
    mov  ax, DGROUP
    mov  ds, ax
    mov  event, EV_INT3
    jmp  SHORT stopped
_t_int1:
    push ds
    push ax
    mov  ax, DGROUP
    mov  ds, ax
    mov  event, EV_INT1
stopped:
    cmp  _t_running, 0
    jne  st_save
    pop  ax                         ; not in the program
    pop  ds
    iret
st_save:
    pop  r_ax
    pop  r_ds
    pop  r_ip
    pop  r_cs
    pop  r_fl
    mov  r_bx, bx
    mov  r_cx, cx
    mov  r_dx, dx
    mov  r_si, si
    mov  r_di, di
    mov  r_bp, bp
    mov  r_sp, sp
    mov  r_ss, ss
    mov  r_es, es
    jmp  SHORT leave_it
; the program has ended (its PSP:0Ah): DOS is back with our PSP
_t_end:
    cli
    mov  ax, DGROUP
    mov  ds, ax
    mov  event, EV_EXIT
leave_it:
    mov  _t_running, 0
    mov  ss, own_ss
    mov  sp, own_sp
    mov  ax, event
back:
    cld
    popf
    pop  es
    pop  ds
    pop  di
    pop  si
    pop  bp
    retf                            ; (outside of t_go's PROC)

; INT 1Bh: Ctrl+Break. In the program: INT 3 is written over all
; statements, so that it stops at the next one.
PUBLIC _t_int1b
_t_int1b:
    push ax
    push ds
    mov  ax, DGROUP
    mov  ds, ax
    cmp  _t_detached, 0
    jne  ib_old
    mov  _t_brk, 1
    cmp  _t_running, 0
    je   ib_done
    cmp  _t_armed, 0
    jne  ib_done
    mov  _t_armed, 1
    push bx
    push cx
    push dx
    push si
    push di
    push bp
    push es
    cli
    mov  isr_sp, sp
    mov  isr_ss, ss
    mov  ss, own_ss                 ; the debugger waits in t_go: its stack
    mov  sp, own_sp                 ; is free below what t_go put there
    sub  sp, 32
    sti
    cld
    call _t_arm
    cli
    mov  ax, DGROUP
    mov  ds, ax
    mov  ss, isr_ss
    mov  sp, isr_sp
    pop  es
    pop  bp
    pop  di
    pop  si
    pop  dx
    pop  cx
    pop  bx
ib_done:
    pop  ds
    pop  ax
    iret
ib_old:
    push bp                         ; jump to the old handler
    mov  bp, sp
    push _t_old1b+2
    push _t_old1b
    mov  ax, [bp+4]
    mov  ds, [bp+2]
    mov  bp, [bp]
    ; stack: old (2 words), bp, ds, ax, then the interrupt's words
    retf 6

; while the debugger itself runs: Ctrl+C is ignored, a device error is
; reported by the DOS call
PUBLIC _t_int23, _t_int24
_t_int23:
    iret
_t_int24:
    mov  al, 3
    iret

; int __cdecl t_load(const char far *path, void far *block): loads a
; program without running it; 0 or DOS's error
PUBLIC _t_load
_t_load PROC FAR
    push bp
    mov  bp, sp
    push si
    push di
    push ds
    push es
    lds  dx, [bp+6]
    les  bx, [bp+10]
    push bp
    mov  WORD PTR cs:ld_ss, ss
    mov  WORD PTR cs:ld_sp, sp
    mov  ax, 4B01h
    int  21h
    cli
    mov  ss, WORD PTR cs:ld_ss
    mov  sp, WORD PTR cs:ld_sp
    sti
    pop  bp
    jc   ld_done
    xor  ax, ax
ld_done:
    cld
    pop  es
    pop  ds
    pop  di
    pop  si
    pop  bp
    ret
ld_ss DW 0
ld_sp DW 0
_t_load ENDP

TRAP_TEXT ENDS
END
