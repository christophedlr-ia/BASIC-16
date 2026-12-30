DECLARE FUNCTION counter% CDECL (BYVAL x AS INTEGER)
DECLARE SUB BasTotal (x&)
OPEN "RES" FOR OUTPUT AS #1
PRINT #1, counter%(5); counter%(6)
t& = 7
BasTotal t&
PRINT #1, t&
BasTotal t&
PRINT #1, t&
CLOSE
SYSTEM
