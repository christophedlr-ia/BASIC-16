' /D /X: overflow, subscripts and RETURN are checked
DEFINT A-Z
TYPE r
 n AS INTEGER
 s AS STRING * 3
END TYPE
DECLARE SUB P (a, z$, x#, q AS r)
DECLARE SUB Rec (n, t&)
DECLARE FUNCTION Up (a())
DEF FNt (x) = x + 1
DIM s(3), g(1 TO 2, 1 TO 2) AS r, w$(3), c@(2), f!(2), u AS STRING * 4
REM $DYNAMIC
DIM d(3), dd#(2, 2)
REM $STATIC
ON ERROR GOTO h
k = 32767
10 k = k + 1
20 k = -32768: k = k - 1
30 k = 200: k = k * 200
40 k = -32768: k = -k
50 k = -32768: k = ABS(k)
60 l& = 70000: k = l&
70 l& = 2147483647: l& = l& + 1
80 l& = -2147483647 - 1: l& = -l&
90 l& = 100000: l& = l& * l&
100 l& = -2147483647: l& = l& - 2
110 k = 4: s(k) = 1
120 s(4) = 1: PRINT "never"
130 g(1, 3).n = 1
140 d(k) = 1
150 w$(k) = "x"
160 PRINT s(-1)
170 k = FNt(5): PRINT k
200 k = 3: s(k) = 5: d(k) = s(k) * 2: w$(k) = "abc": g(2, 2).n = 7: g(2, 2).s = "xy"
c@(2) = 1.25: f!(1) = c@(2) * 2: dd#(1, 2) = f!(1) + 1
PRINT s(3); d(3); w$(3); g(2, 2).n; g(2, 2).s; c@(2); f!(1); dd#(1, 2)
CALL P(s(k), w$(k), dd#(1, 2), g(2, 2))
CALL P(d(k), w$(1), f!(1) + 0, g(1, 1))
PRINT s(3); d(3); w$(3); w$(1); dd#(1, 2); g(2, 2).n; g(2, 2).s; g(1, 1).n
SWAP s(1), s(3): SWAP d(1), d(3): SWAP w$(1), w$(2): SWAP g(1, 1), g(2, 2): SWAP dd#(1, 2), dd#(0, 0)
PRINT s(1); s(3); d(1); d(3); w$(2); g(1, 1).n; dd#(0, 0)
PRINT Up(s()); Up(d())
t& = 0: Rec 5, t&: PRINT t&
GOSUB a: k = 2: ON k GOSUB a, b
u = "wxyz": PRINT u; LEN(w$(3)); ASC(w$(3)); MID$(w$(3), 2)
MID$(w$(3), 1, 1) = "Q": LSET w$(3) = "R": PRINT w$(3)
FOR l& = 1 TO 3: PRINT l&; : NEXT: PRINT
FOR k = 3 TO 1 STEP -1: PRINT k; : NEXT: PRINT
s(2) = 9: ERASE s: PRINT s(2): ERASE d
210 PRINT d(1)
READ s(2), w$(0), dd#(0, 1): PRINT s(2); w$(0); dd#(0, 1)
DATA 4, five, 6.5
220 k = 5 \ s(0)
230 PRINT UBOUND(d)
IF s(2) > 3 AND s(2) < 9 THEN PRINT "ok" ELSE PRINT "bad"
SELECT CASE s(2)
CASE 1: PRINT "one"
CASE s(2): PRINT "same"
END SELECT
PRINT "end"
END
a: PRINT "a": RETURN
b: PRINT "b": RETURN
h: PRINT "err"; ERR; "line"; ERL: RESUME NEXT

SUB P (a, z$, x#, q AS r)
  a = a + 1: z$ = z$ + "!": x# = x# * 2: q.n = q.n + 1: q.s = "zz"
END SUB

SUB Rec (n, t&)
  DIM w(n) AS LONG
  STATIC v()
  DIM v(6)
  w(n) = n: v(n) = n: t& = t& + w(n) + v(n)
  IF n > 0 THEN Rec n - 1, t&
END SUB

FUNCTION Up (a())
  a(0) = a(0) + 1
  Up = a(0) + UBOUND(a)
END FUNCTION
