' TRY: numbers, FINALLY, exits, nesting, GOTO
DEFINT A-Z
DECLARE SUB Deep (n)
DECLARE SUB Fin (n)
DECLARE FUNCTION F$ (n)
DECLARE FUNCTION Rec (n)
DIM a(5) AS INTEGER, z AS INTEGER
TRY
  PRINT "a"; : ERROR 53: PRINT "no"
CATCH
  PRINT "caught"; ERR
END TRY
PRINT ERR
TRY
  z = 0: PRINT 5 \ z
CATCH WHEN ERR = 6
  PRINT "overflow"
CATCH WHEN ERR = 11
  PRINT "div"; ERR
FINALLY
  PRINT "fin"; ERR
END TRY
TRY
  PRINT "ok"
FINALLY
  PRINT "fin2"
END TRY
TRY
  TRY
    THROW 7
  CATCH WHEN ERR = 8
    PRINT "no"
  FINALLY
    PRINT "inner";
  END TRY
CATCH
  PRINT "outer"; ERR
END TRY
TRY
  TRY
    THROW (4) + 1
  CATCH
    PRINT "re"; : THROW
  FINALLY
    PRINT "f"; ERR;
  END TRY
CATCH
  TRY
    ERROR 70
  CATCH
    PRINT "in"; ERR;
  END TRY
  PRINT "out"; ERR
END TRY
Deep 5
TRY
  Fin 3
CATCH
  PRINT "main"; ERR
END TRY
FOR i = 1 TO 5
  TRY
    IF i = 2 THEN GOTO nxt
    IF i = 4 THEN EXIT FOR
    PRINT i;
  CATCH
  END TRY
nxt:
NEXT i
PRINT "i"; i
FOR i = 1 TO 5
  TRY
    IF i = 2 THEN EXIT TRY
    IF i = 4 THEN EXIT FOR
    PRINT i;
  FINALLY
    PRINT "f";
  END TRY
NEXT i
PRINT "i"; i
PRINT F$(1); F$(2); "|"; F$(3)
PRINT Rec(4)
x$ = "x"
FOR i = 1 TO 100
  TRY
    y$ = x$ + "abc" + F$(9) + STR$(i)
  CATCH
    z = z + 1
  END TRY
NEXT i
PRINT z
GOSUB s
TRY
  a(z) = 1
  PRINT "nocheck"
CATCH
  PRINT ERR
END TRY
OPEN "NOFILE.XXX" FOR INPUT AS #1
END
s:
TRY
  ERROR 5
CATCH
  PRINT "gosub"; ERR
END TRY
RETURN
SUB Deep (n)
  DIM l AS STRING: l = STRING$(20, 64 + n)
  IF n > 0 THEN
    TRY
      Deep n - 1
    CATCH WHEN n = 4
      PRINT "deep"; n; ERR; l
    END TRY
  ELSE
    ERROR 9
  END IF
END SUB
SUB Fin (n)
  TRY
    IF n = 0 THEN ERROR 62
    Fin n - 1
  FINALLY
    PRINT "F"; n;
  END TRY
END SUB
FUNCTION F$ (n)
  TRY
    SELECT CASE n
    CASE 1: F$ = "one": EXIT FUNCTION
    CASE 2: ERROR 1
    CASE 9: b$ = SPACE$(300): ERROR 2
    END SELECT
    F$ = "three"
  CATCH WHEN ERR = 1
    F$ = "two"
    EXIT FUNCTION
  FINALLY
    IF n < 9 THEN PRINT "<"; n; ">";
  END TRY
END FUNCTION
FUNCTION Rec (n)
  IF n = 0 THEN Rec = 0: EXIT FUNCTION
  TRY
    Rec = n + Rec(n - 1)
    IF n = 2 THEN ERROR 40
  CATCH
    Rec = 100
  END TRY
END FUNCTION
