' Error handlers and procedures (compiled with /X): which handler runs
' (local handlers of the callers first, then the module's, where the
' error happened), RESUME in each case, GOSUB in a handler, DEF FN,
' ON LOCAL ERROR RESUME NEXT, RESUME label leaving procedures
DECLARE SUB S (N%)
DECLARE SUB T (N%)
DECLARE SUB U ()
DECLARE FUNCTION F# (X#)
DEF FNR% (X%)
  FNR% = 100 \ X%
END DEF
ON ERROR GOTO Main
T 1
PRINT "after T"; ERR; ERL
10 PRINT "fnr"; FNR%(0)
U
PRINT "f"; F#(2)
20 S 3
PRINT "not here"
Cont:
FOR I = 1 TO 3
40 IF I = 2 THEN ERROR 50
PRINT "i"; I
NEXT
ON ERROR GOTO 0
T 2
PRINT "end"
END
Main:
PRINT "main"; ERR; ERL
GOSUB Report
IF ERR = 61 THEN RESUME 30
RESUME NEXT
Report:
PRINT " report"; ERR
RETURN
30 PRINT "at 30"
GOTO Cont
SUB S (N%)
50 PRINT "S"; N%
  IF N% = 3 THEN ERROR 61
60 PRINT "S after"
END SUB
SUB T (N%)
  ON LOCAL ERROR GOTO LH
70 S N%
80 PRINT "T after"; ERR
  EXIT SUB
LH:
  PRINT "T local"; ERR; ERL
  RESUME NEXT
END SUB
SUB U
  ON LOCAL ERROR RESUME NEXT
  ERROR 5
  PRINT "U err"; ERR
  Z% = 0: X = 1 \ Z%
  PRINT "U x"; X
END SUB
FUNCTION F# (X#)
  F# = X# * 2
  ERROR 13
  F# = X# * 3
END FUNCTION
