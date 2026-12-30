' /R: arrays in row-major order (the last subscript varies fastest)
DEFINT A-Z
DECLARE SUB Show (a())
DIM s(1 TO 2, 0 TO 3), t&(1, 2, 3)
REM $DYNAMIC
DIM d(1 TO 2, 0 TO 3)
REM $STATIC
FOR i = 1 TO 2: FOR j = 0 TO 3: s(i, j) = i * 10 + j: d(i, j) = s(i, j): NEXT j, i
PRINT VARPTR(s(1, 1)) - VARPTR(s(1, 0)); VARPTR(s(2, 0)) - VARPTR(s(1, 0))
PRINT VARPTR(d(1, 1)) - VARPTR(d(1, 0)); VARPTR(d(2, 0)) - VARPTR(d(1, 0))
i = 1: j = 1: k = 1
PRINT VARPTR(t&(i, j, k)) - VARPTR(t&(0, 0, 0))
PRINT LBOUND(s, 1); UBOUND(s, 1); LBOUND(s, 2); UBOUND(s, 2)
PRINT LBOUND(d, 1); UBOUND(d, 1); LBOUND(d, 2); UBOUND(d, 2)
k = 2: PRINT UBOUND(d, k); UBOUND(s, k)
Show s(): Show d()
REDIM d(3 TO 5, 7 TO 8)
n = 100: FOR i = 3 TO 5: FOR j = 7 TO 8: d(i, j) = n: n = n + 1: NEXT j, i
Show d()
REDIM PRESERVE d(3 TO 7, 7 TO 8)
Show d()
DATA 1, 2, 3
READ s(1, 0), s(1, 1), s(2, 0)
PRINT s(1, 0); s(1, 1); s(2, 0)
SWAP s(1, 0), d(3, 7): PRINT s(1, 0); d(3, 7)
n = 0: ERASE s: PRINT s(1, 1)
END

SUB Show (a())
  PRINT LBOUND(a); UBOUND(a); LBOUND(a, 2); UBOUND(a, 2);
  FOR i = LBOUND(a, 2) TO UBOUND(a, 2)
    FOR j = LBOUND(a, 1) TO UBOUND(a, 1): PRINT a(i, j); : NEXT
  NEXT
  PRINT
END SUB
