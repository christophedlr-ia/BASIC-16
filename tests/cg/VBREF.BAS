' Classes: STATIC, recursion, NOTHING, errors, order of the releases
DEFINT A-Z
CLASS Res
  PUBLIC Nm AS STRING
  SUB NEW (n AS STRING): Nm = n: PRINT "+"; n; " "; : END SUB
  SUB FINALIZE: PRINT "-"; Nm; " "; : END SUB
  FUNCTION Self () AS Res: Self = ME: END FUNCTION
  FUNCTION Sng! (x AS SINGLE): Sng! = x * 2: END FUNCTION
  FUNCTION Lng& (x AS LONG): Lng& = x + LEN(Nm): END FUNCTION
  FUNCTION Fact& (n)
    IF n < 2 THEN Fact& = 1 ELSE Fact& = n * Fact&(n - 1)
  END FUNCTION
  SUB Suicide (r AS Res)
    r = NOTHING
    PRINT "still "; Nm; " ";
  END SUB
  SUB Fail
    ERROR 53
  END SUB
END CLASS
CLASS Cnt
  PRIVATE n, a(1 TO 2, 3) AS STRING, r(3) AS Res
  FUNCTION Nxt STATIC
    tm = tm + 1
    n = n + 1
    Nxt = tm * 10 + n
  END FUNCTION
  SUB Fill
    FOR i = 1 TO 2: FOR j = 0 TO 3: a(i, j) = CHR$(64 + i) + CHR$(48 + j): NEXT j, i
    r(1) = NEW Res("r1"): r(3) = NEW Res("r3")
  END SUB
  FUNCTION Dump$
    FOR i = LBOUND(a) TO UBOUND(a): FOR j = 0 TO UBOUND(a, 2): d$ = d$ + a(i, j): NEXT j, i
    Dump$ = d$
  END FUNCTION
  SUB Drop: ERASE r, a: END SUB
END CLASS
DECLARE FUNCTION Keep (x AS Res) AS Res
DECLARE SUB Locals ()
DIM a AS Res, b AS Res, c AS NEW Cnt, d AS NEW Cnt
a = NEW Res("one")
a = a.Self.Self
PRINT a.Self.Nm; a.Sng!(1.5); a.Lng&(100000); a.Fact&(6)
a.Suicide a
PRINT "| "; a IS NOTHING
PRINT c.Nxt; c.Nxt; d.Nxt
CALL c.Fill: d.Fill
PRINT c.Dump$; " "; d.Dump$
c.Drop
PRINT "| "; c.Dump$; "|"
d = NOTHING: PRINT
b = Keep(NEW Res("k")): b = Keep(b): PRINT b.Nm
Locals
PRINT
IF NEW Res("t") IS NOTHING THEN PRINT "?" ELSE PRINT "new"
PRINT NEW Res("u") IS b
ON ERROR GOTO h
b.Fail
PRINT b.Nm; ERR
a.Fail
b = NOTHING
PRINT
END
h: PRINT "err"; ERR;
RESUME NEXT
FUNCTION Keep (x AS Res) AS Res STATIC
  DIM last AS Res
  last = x
  Keep = last
END FUNCTION
SUB Locals
  DIM l1 AS NEW Res("l1"), arr(1 TO 2) AS Res
  arr(1) = l1: arr(2) = NEW Res("l2")
END SUB
