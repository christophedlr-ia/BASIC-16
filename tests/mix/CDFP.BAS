' CDECL functions that return SINGLE, DOUBLE and CURRENCY (CDFP.ASM)
DEFINT A-Z
DECLARE FUNCTION halfs! CDECL (BYVAL a%, x!)
DECLARE FUNCTION halfd# CDECL (BYVAL a%, BYVAL x#)
DECLARE FUNCTION nextc@ CDECL (BYVAL a%)
DECLARE FUNCTION tag$ CDECL ALIAS "_tagstr" (s$, BYVAL n%)
DIM x AS SINGLE, c AS CURRENCY, d AS DOUBLE
x = 7
PRINT halfs!(1, x)
PRINT halfs!(1, x) + halfs!(3, x) * 2
d = halfd#(2, 5#) + 1
PRINT d; halfd#(1, d) - halfd#(5, d)
PRINT halfd#(1, halfd#(1, 10#))
c = nextc@(3)
PRINT c; nextc@(4) + nextc@(5)
IF halfs!(2, 5) > halfd#(1, 5#) THEN PRINT "more" ELSE PRINT "less"
a$ = tag$("ab" + "cd", 2)
PRINT a$; LEN(tag$(a$, 1))
FOR i = 1 TO 200: x = halfs!(i, 1): NEXT
PRINT x
