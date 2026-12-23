' ON ERROR, RESUME, ERROR, ERR, ERL (compiled with /X)
DECLARE SUB S ()
DECLARE FUNCTION F% (N%)
DEFINT A-Z
DIM A(5)
ON ERROR GOTO Handler
PRINT "start"
ERROR 5
PRINT "after 5"
100 X = 0: Y = 10 \ X: PRINT "y ="; Y
110 X = 0: IF X = 0 THEN Z = 1 \ X: PRINT "then" ELSE PRINT "else"
PRINT "after if"
FOR I = 4 TO 7: A(I) = I: PRINT I;: NEXT: PRINT
GOSUB Sub1
PRINT "f ="; F(3)
S
D = 0
200 Tries = Tries + 1: Q = 7 \ D: PRINT "tries"; Tries; Q
ON ERROR GOTO Other
ERROR 7
PRINT "not here"
300 PRINT "at 300"; ERL; ERR
ON ERROR RESUME NEXT
ERROR 9: PRINT "skipped err"; ERR
L& = 70000: K = L&: PRINT "k"; K; ERR
ON ERROR GOTO 0
PRINT "end"
END
Handler:
PRINT "err"; ERR; "line"; ERL
Count = Count + 1: IF Count > 30 THEN PRINT "loop": END
IF ERR = 11 AND ERL = 200 THEN D = 1: RESUME
IF ERR = 11 AND X = 0 AND ERL = 100 THEN X = 2: RESUME
RESUME NEXT
Other:
PRINT "other"; ERR; ERL
RESUME 300
Sub1:
400 PRINT "sub1"
X = 0: PRINT 5 \ X
RETURN
SUB S
  ON LOCAL ERROR GOTO LocalH
  PRINT "in S"
  ERROR 61
  PRINT "S again"
  EXIT SUB
LocalH:
  PRINT "local"; ERR
  RESUME NEXT
END SUB
FUNCTION F% (N%)
  F% = N% * 2
  ERROR 6
  F% = N% * 3
END FUNCTION
