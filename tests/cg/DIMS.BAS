' Arrays of more than 8 dimensions, large character arrays, records of
' dynamic arrays as arguments
DEFINT A-Z
TYPE pt
 x AS INTEGER
 y AS LONG
END TYPE
TYPE rec
 n AS INTEGER
 p AS pt
 s AS STRING * 5
END TYPE
DECLARE SUB Chg (r AS rec, p AS pt)
DECLARE SUB Mov (p AS pt)
DECLARE SUB Lcl ()
DECLARE FUNCTION Tot& (r AS rec)
DECLARE SUB Nine (a(), i)
DIM a(1, 1, 1, 1, 1, 1, 1, 1, 1), c(-20000 TO 20000) AS STRING * 1
REM $DYNAMIC
DIM b(1, 1, 1, 1, 1, 1, 1, 1, 1, 1), r(1 TO 4) AS rec, w$(1, 1, 1, 1, 1, 1, 1, 1, 1)
DIM SHARED g(3) AS pt
i = 1
a(i, 0, 1, 0, 1, 0, 1, 0, 1) = 5: a(1, 1, 1, 1, 1, 1, 1, 1, 1) = 9
PRINT a(1, 0, 1, 0, 1, 0, 1, 0, 1); a(1, 1, 1, 1, 1, 1, 1, i, i); UBOUND(a, 9)
b(i, 0, 1, 0, 1, 0, 1, 0, i, 0) = 6: b(0, 0, 0, 0, 0, 0, 0, 0, 0, i) = 7
PRINT b(1, 0, 1, 0, 1, 0, 1, 0, 1, 0); b(0, 0, 0, 0, 0, 0, 0, 0, 0, 1); UBOUND(b, 10)
w$(0, 1, 0, 1, 0, 1, 0, 1, 0) = "nine": PRINT w$(0, i, 0, 1, 0, 1, 0, i, 0)
Nine a(), i: Nine b(), 0
j = 20000: c(j) = "z": c(-j) = "a": PRINT c(20000); c(-20000); LBOUND(c); UBOUND(c)
i = 2: r(2).n = 10: r(2).p.x = 20: r(2).p.y = 70000: r(2).s = "hello"
r(3).p.y = 5
Chg r(i), r(i + 1).p
PRINT r(2).n; r(2).p.x; r(2).p.y; r(2).s; r(3).p.x; r(3).p.y
PRINT Tot&(r(i)); Tot&(r(1))
g(1).x = 1: Mov g(1): PRINT g(1).x; g(1).y; UBOUND(g)
Lcl
END

SUB Chg (r AS rec, p AS pt)
  r.n = r.n + 1: r.p.y = r.p.y + 1: r.s = "bye": p.x = 7: p.y = p.y * 2
END SUB

SUB Lcl
  DIM q(2) AS rec
  k = 1: q(k).n = 3: q(k).s = "loc"
  Chg q(k), q(0).p
  PRINT q(1).n; q(1).s; q(0).p.x; Tot&(q(1))
END SUB

SUB Mov (p AS pt)
  p.y = p.x + 100
END SUB

SUB Nine (a(), i)
  IF UBOUND(a, 9) <> 1 THEN PRINT "bad"
  PRINT LBOUND(a, 9); UBOUND(a, 3)
END SUB

FUNCTION Tot& (r AS rec)
  Tot& = r.n + r.p.x + r.p.y
END FUNCTION
