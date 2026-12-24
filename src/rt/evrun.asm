; BASIC-16 runtime: running event handlers. The check routine of a module
; compiled with /V or /W jumps to B$EVK1 with a far return address to the
; BASIC code; the handler of an event that happened runs as a GOSUB of the
; module level, then the code goes on. As observed with BC 7.1, one check
; runs one handler: other events wait for the next check.

.8086
DGROUP GROUP _DATA
_DATA SEGMENT WORD PUBLIC 'DATA'
EXTRN ev_level:WORD, rt_frame:WORD, ev_back:WORD, ev_left:WORD
PUBLIC ev_cs, ev_ip
ev_ip DW 0              ; the handler to run (ev_next)
ev_cs DW 0
_DATA ENDS

B16_TEXT SEGMENT WORD PUBLIC 'BC_CODE'
ASSUME CS:B16_TEXT, DS:DGROUP
EXTRN ev_next:FAR, ev_done:FAR

PUBLIC B$EVK1
B$EVK1 PROC FAR
    call ev_next                    ; AX = the event, 0: none
    or   ax, ax
    jnz  ek_run
    ret
ek_run:
    push ax
    push bp
    push si
    push di
    push rt_frame
    mov  bx, rt_frame               ; the frame of the module level
ek_up:
    cmp  WORD PTR [bx-2], 0
    je   ek_top
    mov  bx, [bx-2]
    jmp  ek_up
ek_top:
    push [bx-0Eh]
    push [bx-10h]
    mov  ev_back, OFFSET ev_ret
    mov  ev_back+2, cs
    mov  ev_left, OFFSET ev_leave
    mov  ev_left+2, cs
    mov  rt_frame, bx
    mov  bp, bx
    mov  ax, [bx-0Ah]
    mov  [bx-10h], ax               ; its GOSUBs and SP: see stmt_sp
    mov  [bx-0Eh], sp
    inc  WORD PTR [bx-0Ah]
    xor  ax, ax                     ; RETURN to offset 0: to ev_ret
    push ax
    jmp  DWORD PTR ev_ip

; RETURN of a handler (B$RETA)
ev_ret:
    call unwind
    push cx
    call ev_done
    ret                             ; (others wait for the next check)

; restores what ek_run saved; CX = the event
unwind:
    pop  ax
    mov  bx, rt_frame
    pop  [bx-10h]
    pop  [bx-0Eh]
    pop  rt_frame
    pop  di
    pop  si
    pop  bp
    pop  cx
    push ax
    retn                            ; (near, though in a FAR procedure)

; RETURN label of a handler (B$RELA), which goes on at DX:AX and then
; jumps to the label: what was running is dropped
ev_leave:
    mov  ev_ip, ax                  ; (unwind changes the registers)
    mov  ev_cs, dx
    call unwind
    push cx
    mov  bx, rt_frame
el_up:
    cmp  WORD PTR [bx-2], 0
    je   el_top
    inc  ev_level
    mov  bx, [bx-2]
    jmp  el_up
el_top:
    pop  cx
    mov  rt_frame, bx
    mov  bp, bx
    mov  ax, [bx-0Eh]
    mov  dx, [bx-0Ah]
    sub  dx, [bx-10h]               ; GOSUBs since then
    or   ax, ax
    jnz  el_sp
    lea  ax, [bx-12h]
    sub  ax, [bx-8]
    mov  dx, [bx-0Ah]
el_sp:
    shl  dx, 1
    sub  ax, dx
    cli
    mov  sp, ax
    sti
    push ev_cs
    push ev_ip
    push cx
    call ev_done
    ret
B$EVK1 ENDP

; the user event: CALL SetUEvent
EXTRN ev_user:FAR
PUBLIC SETUEVENT
SETUEVENT PROC FAR
    call ev_user
    ret
SETUEVENT ENDP

B16_TEXT ENDS
END
