' String space: compaction, string arrays, REDIM PRESERVE, a$ = a$ + x$
DEFINT A-Z
DECLARE FUNCTION Rev$ (s$)
' $DYNAMIC
DIM a$(100)
FOR pass = 1 TO 30
  FOR i = 0 TO 100
    a$(i) = STRING$(200 + (i * 7 + pass) MOD 150, CHR$(65 + (i + pass) MOD 26))
  NEXT
  t$ = ""
  FOR i = 0 TO 100 STEP 10
    t$ = t$ + LEFT$(a$(i), 3)
  NEXT
  IF pass MOD 10 = 0 THEN PRINT pass; LEN(t$); t$
NEXT
s& = 0
FOR i = 0 TO 100: s& = s& + LEN(a$(i)): NEXT
PRINT s&
REDIM PRESERVE a$(150)
PRINT LEN(a$(100)); LEN(a$(150)); LEFT$(a$(99), 5)
SWAP a$(1), a$(2)
PRINT LEFT$(a$(1), 2); LEFT$(a$(2), 2)
ERASE a$
DIM b&(10, 5)
b&(3, 4) = 70000: PRINT b&(3, 4); UBOUND(b&, 1); UBOUND(b&, 2)
REDIM b&(2 TO 4, 1)
PRINT b&(3, 1); LBOUND(b&)
x$ = "hello"
FOR i = 1 TO 500: x$ = Rev$(x$): NEXT
PRINT x$
big$ = ""
FOR i = 1 TO 100: big$ = big$ + STRING$(300, "z"): NEXT
PRINT LEN(big$)
END
FUNCTION Rev$ (s$)
  r$ = ""
  FOR i = LEN(s$) TO 1 STEP -1: r$ = r$ + MID$(s$, i, 1): NEXT
  Rev$ = r$
END FUNCTION
