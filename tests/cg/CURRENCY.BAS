' CURRENCY: dynamic arrays, BYVAL, DEF FN, FOR with a variable step,
' SELECT CASE, by-reference elements
DEFINT I-N
DECLARE SUB Bump (C@)
DECLARE FUNCTION Tax@ (BYVAL C@)
DEF FNR@ (X@)
  IF X@ < 0 THEN FNR@ = 0 ELSE FNR@ = X@ * 2
END DEF
' $DYNAMIC
DIM P@(3), Q#(2)
FOR I = 0 TO 3: P@(I) = I * 1.25 + .0001: NEXT
PRINT P@(0); P@(3); P@(1) + P@(2)
Bump P@(2): PRINT P@(2)
SWAP P@(0), P@(3): PRINT P@(0); P@(3)
S@ = .5: FOR C@ = 2 TO 1 STEP -S@: PRINT C@;: NEXT: PRINT
PRINT FNR@(-1); FNR@(2.5); FNR@(P@(1)) + 1
PRINT Tax@(100) * 2 + Q#(1) + 1 / 3
SELECT CASE P@(3)
CASE 0 TO .5: PRINT "low"
CASE ELSE: PRINT "high"
END SELECT
Q#(2) = P@(1) * 1.1: PRINT Q#(2)
END
SUB Bump (C@)
  C@ = C@ + 100
END SUB
FUNCTION Tax@ (BYVAL C@)
  Tax@ = C@ * .196
END FUNCTION
