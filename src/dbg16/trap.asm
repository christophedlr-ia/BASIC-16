; DBG16: goes from the debugger to the program and back.
;
; The debugger is a 32-bit program in extended memory. This is its only
; part in real mode: a binary image (code and data in one segment) that
; target.cpp copies to a block of DOS memory; its start is TLow (target.h).
;
; t_go runs the program with the registers of t_regs, and returns, to the
; DOS extender that called it, when the program stops: INT 3 (a
; breakpoint), INT 1 (one instruction done, when the trap flag was set),
; Ctrl+Break or its end. No DOS call is made here: most breakpoints of a
; step are passed without the debugger "entering" DOS (target.cpp).

.8086

EV_INT3  EQU 1
EV_INT1  EQU 2
EV_EXIT  EQU 3
EV_RETRY EQU 4
EV_BREAK EQU 5
EV_SCREEN EQU 6

TRAP_TEXT SEGMENT PARA PUBLIC 'CODE'
ASSUME CS:TRAP_TEXT, DS:TRAP_TEXT, ES:NOTHING, SS:NOTHING
ORG 0
start:
; ---- TLow
    DW t_go, t_load, t_int1, t_int3, t_int1b, t_int23, t_int24, t_end
    DW t_int10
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
t_running  DW 0         ; the program is running
t_brk      DW 0         ; Ctrl+Break
t_armed    DW 0         ; ... and INT 3 was written over all statements
t_detached DW 0         ; Ctrl+Break is not for the debugger
t_old1b    DW 0, 0
t_psp      DW 0         ; the debugger's own
event      DW 0         ; what t_go returns, or DOS's error for t_load
ld_path    DW 0         ; offsets of the name and of the block of 4B01h
ld_block   DW 0
t_lazy     DW 0         ; the program's screen is not the visible one
t_old10    DW 0, 0
; ----
own_sp  DW 0
own_ss  DW 0

t_go PROC FAR
    push bp
    push si
    push di
    push ds
    push es
    pushf
    mov  ax, cs
    mov  ds, ax
    cli
    cmp  t_brk, 0                   ; Ctrl+Break before we were here
    je   go_on
    cmp  t_armed, 0
    jne  go_on
    mov  event, EV_RETRY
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
    mov  es, t_psp
    mov  es:[2Eh], sp
    mov  es:[30h], ss
    mov  t_running, 1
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
t_go ENDP

; (interrupts are off)
t_int3:
    push ds
    push ax
    mov  ax, cs
    mov  ds, ax
    mov  event, EV_INT3
    jmp  SHORT stopped
t_int1:
    push ds
    push ax
    mov  ax, cs
    mov  ds, ax
    mov  event, EV_INT1
stopped:
    cmp  t_running, 0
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
t_end:
    cli
    mov  ax, cs
    mov  ds, ax
    mov  event, EV_EXIT
leave_it:
    mov  t_running, 0
    mov  ss, own_ss
    mov  sp, own_sp
back:
    cld
    popf
    pop  es
    pop  ds
    pop  di
    pop  si
    pop  bp
    retf                            ; (outside of t_go's PROC)

; INT 1Bh: Ctrl+Break. The program is stopped there, in the BIOS or
; wherever it is: the debugger writes INT 3 over all statements, and lets
; it go on up to the next one.
t_int1b:
    push ds
    push ax
    mov  ax, cs
    mov  ds, ax
    cmp  t_detached, 0
    jne  ib_old
    mov  t_brk, 1
    cmp  t_running, 0
    je   ib_done
    cmp  t_armed, 0
    jne  ib_done
    mov  event, EV_BREAK
    jmp  st_save
ib_done:
    pop  ax
    pop  ds
    iret
ib_old:
    pop  ax
    pop  ds
    jmp  DWORD PTR cs:t_old1b

; INT 10h: the program is about to use its screen. The debugger brings it
; back, then goes on at t_old10. The functions that only tell what the BIOS
; knows need no screen.
t_int10:
    cmp  cs:t_lazy, 0
    je   v_old
    cmp  cs:t_running, 0
    je   v_old
    cmp  ah, 03h
    je   v_old
    cmp  ah, 0Fh
    je   v_old
    cmp  ah, 1Ah
    je   v_old
    push ds
    push ax
    mov  ax, cs
    mov  ds, ax
    mov  event, EV_SCREEN
    jmp  st_save
v_old:
    jmp  DWORD PTR cs:t_old10

; while the debugger itself runs: Ctrl+C is ignored, a device error is
; reported by the DOS call
t_int23:
    iret
t_int24:
    mov  al, 3
    iret

; loads a program without running it
t_load PROC FAR
    push bp
    push si
    push di
    push ds
    push es
    mov  ax, cs
    mov  ds, ax
    mov  es, ax
    mov  dx, ld_path
    mov  bx, ld_block
    mov  own_ss, ss
    mov  own_sp, sp
    mov  ax, 4B01h
    int  21h
    cli
    mov  ss, cs:own_ss
    mov  sp, cs:own_sp
    sti
    jc   ld_done
    xor  ax, ax
ld_done:
    mov  cs:event, ax
    cld
    pop  es
    pop  ds
    pop  di
    pop  si
    pop  bp
    ret
t_load ENDP

TRAP_TEXT ENDS
END start
