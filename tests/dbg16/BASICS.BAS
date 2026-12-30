' Debugging information: statements, procedures, variables
DEFINT A-Z
CONST Pi# = 3.25, Big& = 100000, Title$ = "a title"
TYPE Spot
    X AS INTEGER
    Y AS LONG
    Label AS STRING * 5
END TYPE
DECLARE FUNCTION Twice# (V#)
DIM SHARED Total AS LONG, Hidden
DIM P AS Spot, Grid(1 TO 3, -1 TO 2) AS SINGLE, Never(5)
REM $DYNAMIC
COMMON Shr%, Cy@
DIM Names$(2)
'$INCLUDE: 'BASICS.BI'
DEF FnAdd (A, B) = A + B
FOR I = 1 TO 3: Total = Total + I: NEXT
IF Total = 6 THEN PRINT "six" ELSE PRINT "not six"
IF Total = 1 THEN
    PRINT "one"
ELSEIF Total = 6 THEN
    P.X = 1
ELSE
    PRINT "other"
END IF
SELECT CASE I
CASE 1, 2
    PRINT "low"
CASE ELSE
    PRINT "high"
END SELECT
DO WHILE I > 0
    I = I - 1
LOOP
Grid(1, 0) = 1: Names$(1) = "x": Shr% = 1: Cy@ = 2
Show P, Names$(), 3, "s"
PRINT Twice#(1.5#); FnAdd(1, 2)
END

REM $STATIC
SUB Show (Q AS Spot, N$(), BYVAL K, S$) STATIC
    SHARED Grid() AS SINGLE, I
    STATIC Times
    DIM Here AS Spot
    Times = Times + 1
    Here = Q
    IF K = 0 THEN EXIT SUB
    I = K
    N$(0) = S$ + STR$(Grid(1, 0)) + STR$(Total)
END SUB

FUNCTION Twice# (V#)
    DIM T(3), D#, S AS STRING
    REDIM U(K)
    T(1) = 1
    D# = V#
    S = "x"
    Twice# = D# * 2
END FUNCTION
