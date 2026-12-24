; BASIC-16 runtime: the timer interrupt (INT 8) for ON TIMER, music and
; the events that are polled, and the keyboard interrupt (INT 9) for ON
; KEY. Installed by event.c and sound.c while they need them.
;
; While music plays, the timer runs 16 times faster (291.3 Hz); DOS's
; handler still gets 18.2 ticks a second.

.8086
DGROUP GROUP _DATA, _BSS

_DATA SEGMENT WORD PUBLIC 'DATA'
EXTRN b$EVTFLG:WORD
PUBLIC tm_period, tm_left, tm_hit, tm_poll, mus_head, mus_tail, mus_on
PUBLIC mus_left, mus_limit, mus_hit, key_hit, key_armed, key_flags, key_scan
tm_period DW 0, 0       ; ON TIMER: ticks of the period (0: off)
tm_left   DW 0, 0
tm_hit    DW 0
tm_poll   DW 0          ; not 0: an event check at each tick
tm_fast   DW 0          ; 1: 16 interrupts a tick
tm_sub    DW 16
mus_head  DW 0          ; the ring of notes: next free, next to play
mus_tail  DW 0
mus_on    DW 0          ; a note is playing
mus_left  DW 0, 0       ; its interrupts left
mus_gate  DW 0, 0       ; the speaker goes off when this many are left
mus_limit DW 0          ; ON PLAY(n)
mus_hit   DW 0
hooks     DW 0          ; users of INT 8 (tm_hook)
have_9    DW 0
old_8     DW 0, 0
old_9     DW 0, 0
key_e0    DB 0
; ON KEY(n), n = 1..31: armed; scan code; shift flags of 15..25 (80h: an
; extended key), 0FFh: any, 0FEh: any, but not an extended key (KEY 11 to 14
; are the arrows of the numeric keypad)
key_armed DB 32 DUP (0)
key_scan  DB 0, 3Bh, 3Ch, 3Dh, 3Eh, 3Fh, 40h, 41h, 42h, 43h, 44h
          DB 48h, 4Bh, 4Dh, 50h
          DB 15 DUP (0), 57h, 58h
key_flags DB 11 DUP (0FFh), 4 DUP (0FEh), 15 DUP (0), 2 DUP (0FFh)
key_hit   DB 32 DUP (0)
_DATA ENDS

_BSS SEGMENT WORD PUBLIC 'BSS'
PUBLIC mus_ring
; 64 notes: divisor (0: silence), length (LONG), gate (LONG), in
; interrupts
mus_ring  DW 320 DUP (?)
_BSS ENDS

B16_TEXT SEGMENT WORD PUBLIC 'BC_CODE'
ASSUME CS:B16_TEXT, DS:DGROUP

int8:
    push ax
    push ds
    mov  ax, DGROUP
    mov  ds, ax
    cmp  tm_fast, 0
    je   t_tick
    push bx
    push dx
    call music
    pop  dx
    pop  bx
    dec  tm_sub
    jz   t_sub
    mov  al, 20h
    out  20h, al
    pop  ds
    pop  ax
    iret
t_sub:
    mov  tm_sub, 16
t_tick:
    mov  ax, tm_period
    or   ax, tm_period+2
    jz   t_poll
    sub  tm_left, 1
    sbb  tm_left+2, 0
    mov  ax, tm_left
    or   ax, tm_left+2
    jnz  t_poll
    mov  ax, tm_period
    mov  tm_left, ax
    mov  ax, tm_period+2
    mov  tm_left+2, ax
    mov  tm_hit, 1
    mov  b$EVTFLG, 1
t_poll:
    cmp  tm_poll, 0
    je   t_old
    mov  b$EVTFLG, 1
t_old:
    pushf
    call DWORD PTR old_8
    pop  ds
    pop  ax
    iret

; one step of the music (AX, BX, DX changed)
music:
    cmp  mus_on, 0
    je   m_next
    sub  mus_left, 1
    sbb  mus_left+2, 0
    mov  ax, mus_left
    or   ax, mus_left+2
    jz   m_next
    mov  ax, mus_left+2
    cmp  ax, mus_gate+2
    jne  m_ret
    mov  ax, mus_left
    cmp  ax, mus_gate
    jne  m_ret
m_quiet:
    in   al, 61h
    and  al, 0FCh
    out  61h, al
m_ret:
    ret
m_next:
    mov  bx, mus_tail
    cmp  bx, mus_head
    jne  m_note
    cmp  mus_on, 0
    je   m_ret
    mov  mus_on, 0
    jmp  m_quiet
m_note:
    ; ON PLAY(n): the queue goes from n notes to n - 1
    mov  ax, mus_head
    sub  ax, bx
    and  ax, 63
    cmp  ax, mus_limit
    jne  m_play
    mov  mus_hit, 1
    mov  b$EVTFLG, 1
m_play:
    lea  ax, [bx+1]
    and  ax, 63
    mov  mus_tail, ax
    mov  ax, bx
    shl  bx, 1
    shl  bx, 1
    add  bx, ax
    shl  bx, 1                      ; 10 bytes a note
    add  bx, OFFSET DGROUP:mus_ring
    mov  mus_on, 1
    mov  ax, [bx+2]
    mov  mus_left, ax
    mov  ax, [bx+4]
    mov  mus_left+2, ax
    mov  ax, [bx+6]
    mov  mus_gate, ax
    mov  ax, [bx+8]
    mov  mus_gate+2, ax
    mov  bx, [bx]
    or   bx, bx
    jz   m_quiet
    mov  al, 0B6h
    out  43h, al
    mov  al, bl
    out  42h, al
    mov  al, bh
    out  42h, al
    in   al, 61h
    or   al, 3
    out  61h, al
    ret

; void tm_hook(int on): one more or one less user of INT 8
PUBLIC tm_hook, tm_speed, key_hook
tm_hook PROC FAR
    push bx
    push dx
    push es
    or   ax, ax
    jz   th_off
    inc  hooks
    cmp  hooks, 1
    jne  th_done
    mov  ax, 3508h
    int  21h
    mov  old_8, bx
    mov  old_8+2, es
    push ds
    push cs
    pop  ds
    mov  dx, OFFSET int8
    mov  ax, 2508h
    int  21h
    pop  ds
    jmp  th_done
th_off:
    dec  hooks
    jnz  th_done
    push ds
    lds  dx, DWORD PTR old_8
    mov  ax, 2508h
    int  21h
    pop  ds
th_done:
    pop  es
    pop  dx
    pop  bx
    ret
tm_hook ENDP

; void tm_speed(int fast)
tm_speed PROC FAR
    push bx
    xor  bx, bx                     ; 65536
    or   ax, ax
    jz   ts_set
    mov  bh, 10h                    ; 4096
ts_set:
    cli
    mov  tm_fast, ax
    mov  tm_sub, 16
    mov  al, 36h
    out  43h, al
    mov  al, bl
    out  40h, al
    mov  al, bh
    out  40h, al
    or   bx, bx
    jnz  ts_done
    in   al, 61h                    ; the speaker is off
    and  al, 0FCh
    out  61h, al
ts_done:
    sti
    pop  bx
    ret
tm_speed ENDP

; ---------------------------------------------------------------------
int9:
    push ax
    push bx
    push cx
    push ds
    mov  ax, DGROUP
    mov  ds, ax
    in   al, 60h
    cmp  al, 0E0h
    jne  k_code
    mov  key_e0, 80h
    jmp  k_old
k_code:
    mov  ah, key_e0
    mov  key_e0, 0
    test al, 80h
    jnz  k_old
    push ds
    mov  bx, 40h
    mov  ds, bx
    mov  bx, 17h
    mov  cl, [bx]                   ; shift state
    pop  ds
    and  cl, 6Fh                    ; (Scroll Lock, Insert do not count)
    test cl, 3
    jz   k_shift
    or   cl, 3
k_shift:
    or   cl, ah
    mov  bx, 31
k_look:
    cmp  key_armed[bx], 0
    je   k_next
    cmp  al, key_scan[bx]
    jne  k_next
    mov  ch, key_flags[bx]
    cmp  ch, 0FFh
    je   k_hit
    cmp  ch, 0FEh
    jne  k_flags
    or   ah, ah
    jz   k_hit
    jmp  k_next
k_flags:
    cmp  ch, cl
    je   k_hit
k_next:
    dec  bx
    jnz  k_look
k_old:
    pop  ds
    pop  cx
    pop  bx
    push ds
    mov  ax, DGROUP
    mov  ds, ax
    push old_9+2
    push old_9
    push bp
    mov  bp, sp
    mov  ds, [bp+6]
    mov  ax, [bp+8]
    pop  bp
    ; stack: old_9 (far), ds, ax: the far return drops the first two words
    retf 4
k_hit:
    mov  key_hit[bx], 1
    mov  b$EVTFLG, 1
    in   al, 61h                    ; the key is taken
    mov  ah, al
    or   al, 80h
    out  61h, al
    mov  al, ah
    out  61h, al
    mov  al, 20h
    out  20h, al
    pop  ds
    pop  cx
    pop  bx
    pop  ax
    iret

; void key_hook(int on)
key_hook PROC FAR
    cmp  ax, have_9
    je   kh_ret
    mov  have_9, ax
    push bx
    push dx
    push es
    or   ax, ax
    jz   kh_off
    mov  ax, 3509h
    int  21h
    mov  old_9, bx
    mov  old_9+2, es
    push ds
    push cs
    pop  ds
    mov  dx, OFFSET int9
    mov  ax, 2509h
    int  21h
    pop  ds
    jmp  kh_done
kh_off:
    push ds
    lds  dx, DWORD PTR old_9
    mov  ax, 2509h
    int  21h
    pop  ds
kh_done:
    pop  es
    pop  dx
    pop  bx
kh_ret:
    ret
key_hook ENDP

B16_TEXT ENDS
END
