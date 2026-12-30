' TRY with objects, released variables, ON ERROR, GOSUB
DEFINT A-Z
CLASS Failure
  PUBLIC Msg AS STRING, Code
  SUB NEW (m AS STRING, c): Msg = m: Code = c: END SUB
  SUB FINALIZE: PRINT "~"; Msg; " "; : END SUB
END CLASS
CLASS Other
  PUBLIC X
END CLASS
CLASS Bad
  PUBLIC N
  SUB FINALIZE
    TRY
      N = 1: ERROR 51
    CATCH
      cnt = ERR
    END TRY
  END SUB
END CLASS
CLASS Worse
  SUB FINALIZE: PRINT "w"; : ERROR 52: END SUB
END CLASS
DECLARE SUB Thrower (n)
DECLARE SUB Mem (n)
DECLARE SUB Lcl ()
DECLARE SUB Wrs ()
DECLARE FUNCTION Obj (n) AS Failure
DEF FNq (x) = x \ (x - 3)
DIM k AS Failure, m0 AS LONG, m1 AS LONG, f0 AS LONG
TRY
  Thrower 1
CATCH o AS Other
  PRINT "other"; o.X
CATCH e AS Failure WHEN e.Code = 2
  PRINT "two"
CATCH e AS Failure
  PRINT "failure "; e.Msg; e.Code; ERR
END TRY
PRINT "kept "; e.Msg
e = NOTHING: PRINT
TRY
  Thrower 2
CATCH e AS Failure
  PRINT "numeric is no object"
CATCH
  PRINT "number"; ERR
END TRY
TRY
  THROW k
CATCH
  PRINT "nothing"; ERR
END TRY
TRY
  k = Obj(1)
CATCH
  PRINT "obj"; ERR
END TRY
' released: objects, arrays, strings
FOR i = 1 TO 2
  IF i = 2 THEN m0 = FRE(""): f0 = FRE(-1)
  FOR j = 1 TO 60
    TRY
      Mem 3
    CATCH
      n = n + 1
    END TRY
  NEXT j
NEXT i
PRINT n; ABS(m0 - FRE("")) < 60; f0 - FRE(-1)
TRY
  Wrs
CATCH
  PRINT "worse"; ERR
END TRY
TRY
  PRINT FNq(4); FNq(3)
CATCH
  PRINT "fn"; ERR
END TRY
' ON ERROR and TRY
ON ERROR GOTO h
TRY
  ERROR 61
CATCH
  PRINT "try first"; ERR
END TRY
ERROR 71
Lcl
TRY
  ERROR 57
FINALLY
  PRINT "fin";
END TRY
PRINT "resumed"
TRY
  GOSUB g
  PRINT "no"
CATCH
  PRINT "gosub"; ERR
END TRY
GOSUB g2
PRINT "back"
ON ERROR RESUME NEXT
TRY
  ERROR 58
CATCH WHEN ERR = 1
END TRY
PRINT "next"; ERR
ON ERROR GOTO 0
TRY
  ON ERROR GOTO h
  Thrower 3
FINALLY
  PRINT "last";
END TRY
PRINT "uncaught"
ON ERROR GOTO 0
TRY
  Thrower 4
FINALLY
  PRINT "end"
END TRY
END
h: PRINT "handler"; ERR;
  TRY
    ERROR 3
  CATCH
    PRINT "in handler"; ERR;
  END TRY
  PRINT ERR
  RESUME NEXT
g: GOSUB gg
RETURN
gg: ERROR 68
RETURN
g2:
  TRY
    GOSUB gg
  CATCH
    PRINT "g2"; ERR
  END TRY
RETURN
SUB Thrower (n)
  DIM lcv AS Failure
  lcv = NEW Failure("local", n)
  IF n = 2 THEN ERROR 33
  THROW NEW Failure("thrown", n)
END SUB
SUB Mem (n)
  DIM a(1 TO n * 100) AS LONG, s(1 TO 20) AS STRING, b AS Bad, x AS STRING
  x = STRING$(200, "x")
  FOR i = 1 TO 20: s(i) = "abc" + x: NEXT i
  b = NEW Bad
  IF n = 0 THEN ERROR 7
  Mem n - 1
END SUB
SUB Lcl
  ON LOCAL ERROR GOTO lh
  TRY
    ERROR 59
  CATCH
    PRINT "lcl"; ERR;
    ERROR 60
  END TRY
  PRINT "after"
  EXIT SUB
lh: PRINT "lh"; ERR
  RESUME NEXT
END SUB
SUB Wrs
  DIM w AS Worse, f AS NEW Failure("wf", 1)
  w = NEW Worse
  ERROR 41
END SUB
FUNCTION Obj (n) AS Failure
  Obj = NEW Failure("result", n)
  ERROR 34
END FUNCTION
