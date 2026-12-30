' Compiled by the real BC with /AH /D /X: INTO, B$LINA, B$ENRD, checked
' subscripts, a CURRENCY DEF FN, PEEK of a SINGLE address
DEFINT A-Z
DECLARE SUB Rec (n, t&)
DECLARE SUB Stat ()
DEF FNhalf@ (x@) = x@ * .5
DIM a(3), c@(1 TO 2, 1 TO 2)
ON ERROR GOTO h
k = 32767
10 k = k + 1
PRINT k; "after"
20 l& = 70000: k = l&
30 a(4) = 1
40 k = 200: k = k * 200
50 m& = 2147483647: m& = m& + 1
t& = 0: CALL Rec(10, t&): PRINT t&
CALL Stat: CALL Stat
c@(1, 2) = 7.5: c@(2, 1) = FNhalf@(c@(1, 2)) + FNhalf@(1)
SWAP c@(1, 2), c@(2, 1)
PRINT c@(1, 2); c@(2, 1); c@(2, 2)
DEF SEG = &H40: s! = &H49: PRINT PEEK(s!) = PEEK(&H49)
s! = 99
60 k = s! * 1000
PRINT "end"
END
h: PRINT "err"; ERR; "line"; ERL: RESUME NEXT

SUB Rec (n, t&)
  DIM w(n) AS LONG
  w(n) = n: t& = t& + w(n)
  IF n > 0 THEN Rec n - 1, t&
END SUB

SUB Stat STATIC
  n = n + 1: PRINT "stat"; n
END SUB
