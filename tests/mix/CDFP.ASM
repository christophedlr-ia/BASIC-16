; CDECL functions with floating-point results: AX = the near address
.8086
.8087
DGROUP GROUP _DATA
_DATA SEGMENT WORD PUBLIC 'DATA'
res DW 4 DUP (0)
two DW 2
sd  DW 0, 0
_DATA ENDS
T_TEXT SEGMENT WORD PUBLIC 'CODE'
ASSUME CS:T_TEXT, DS:DGROUP
EXTRN STRINGASSIGN:FAR, STRINGLENGTH:FAR
PUBLIC _halfs, _halfd, _nextc, _tagstr
; x / 2 + a
_halfs PROC FAR
 push bp
 mov bp,sp
 mov bx,[bp+8]
 fld DWORD PTR [bx]
 fidiv two
 fiadd WORD PTR [bp+6]
 fstp DWORD PTR res
 fwait
 mov ax,OFFSET DGROUP:res
 pop bp
 ret
_halfs ENDP
_halfd PROC FAR
 push bp
 mov bp,sp
 fld QWORD PTR [bp+8]
 fidiv two
 fiadd WORD PTR [bp+6]
 fstp QWORD PTR res
 fwait
 mov ax,OFFSET DGROUP:res
 pop bp
 ret
_halfd ENDP
; a + 0.0001
_nextc PROC FAR
 push bp
 mov bp,sp
 mov ax,10000
 imul WORD PTR [bp+6]
 add ax,1
 adc dx,0
 mov res,ax
 mov res+2,dx
 mov ax,dx
 cwd
 mov res+4,dx
 mov res+6,dx
 mov ax,OFFSET DGROUP:res
 pop bp
 ret
_nextc ENDP
; the string without its first n characters
_tagstr PROC FAR
 push bp
 mov bp,sp
 push [bp+6]
 call STRINGLENGTH
 sub ax,[bp+8]
 mov bx,[bp+6]
 mov dx,[bx+2]
 add dx,[bp+8]
 push ds
 push dx
 push ax
 push ds
 mov ax,OFFSET DGROUP:sd
 push ax
 xor ax,ax
 push ax
 call STRINGASSIGN
 mov ax,OFFSET DGROUP:sd
 pop bp
 ret
_tagstr ENDP
T_TEXT ENDS
END
