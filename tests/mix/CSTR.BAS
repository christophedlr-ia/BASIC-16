' A C module (CSTR.C): strings, SEG, far and huge data, communal
' variables, B_OnExit
DEFINT A-Z
DECLARE FUNCTION addstr$ (s1$, s2$)
DECLARE SUB upstr (s$)
DECLARE SUB sumarr CDECL (SEG a%, BYVAL n%, total&)
DECLARE FUNCTION counter% CDECL ()
DECLARE FUNCTION farsum& CDECL (BYVAL n%)
DECLARE SUB onbye CDECL (BYVAL n%)
DIM a(1 TO 10)
a$ = "To be": b$ = ", or not"
c$ = addstr$(a$, b$)
PRINT c$; LEN(c$)
FOR i = 1 TO 300: c$ = addstr$(a$ + b$, STR$(i)): NEXT
PRINT c$
CALL upstr(c$)
PRINT c$
FOR i = 1 TO 10: a(i) = i * 1000: NEXT
CALL sumarr(a(1), 10, t&)
PRINT t&
PRINT counter%; counter%; counter%
PRINT farsum&(1000)
CALL onbye(1)
CALL onbye(2)
PRINT "end"
