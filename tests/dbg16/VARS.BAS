' variables: shown and changed; the calls; results
DEFINT A-Z
CONST Pi# = 3.25, Title$ = "a title", Half! = .5
TYPE Spot
    X AS INTEGER
    Y AS LONG
    Label AS STRING * 5
END TYPE
TYPE Box
    A AS Spot
    B AS Spot
    W AS DOUBLE
END TYPE
DECLARE FUNCTION Fact& (N)
DECLARE FUNCTION Twice# (V#)
DECLARE FUNCTION Join$ (A$, B$)
DECLARE SUB Show (Q AS Spot, L$(), BYVAL K, S$)
DIM SHARED Total AS LONG, Grid(1 TO 3, -1 TO 2) AS SINGLE
DIM P AS Spot, R AS Box, Boxes(1) AS Box, F5 AS STRING * 5
REM $DYNAMIC
DIM Names$(2), Big&(3)
DEF FnAdd (A, B) = A + B
I = 7: I& = 70000: S! = .1: D# = 1 / 3: C@ = -12.34
S$ = "text": T$ = "tab" + CHR$(9) + "q" + CHR$(34): E$ = ""
P.X = 1: P.Y = 100000: P.Label = "abc"
R.B = P: R.W = 2.5: Boxes(1) = R
A.Dot = 5
Grid(1, -1) = 1: Grid(3, 2) = 1.5: Names$(1) = "one": Big&(2) = -1
Total = 3
STOP
PRINT I; I&; S!; D#; C@
PRINT S$; "/"; T$; "/"; F5; "/"; Names$(2); "/"; P.X; P.Label; R.A.Y; Total
PRINT Grid(2, 0); Boxes(0).B.Label
ERASE Big&
PRINT Fact&(3)
PRINT Twice#(1.5#); Join$("ab", S$)
Show P, Names$(), 3, "s"
PRINT FnAdd(1, 2); Names$(0); I
END

FUNCTION Fact& (N)
    IF N <= 1 THEN
        Fact& = 1
    ELSE
        Fact& = N * Fact&(N - 1)
    END IF
END FUNCTION

FUNCTION Twice# (V#)
    Twice# = V# * 2
END FUNCTION

FUNCTION Join$ (A$, B$)
    Join$ = A$ + "+" + B$
    PRINT "join"
END FUNCTION

SUB Show (Q AS Spot, L$(), BYVAL K, S$)
    SHARED I
    STATIC Times
    DIM Here AS Spot, W(2), Z$
    Times = Times + 1
    REDIM U$(K)
    Here = Q
    U$(3) = S$
    Z$ = "local"
    L$(0) = S$ + Z$ + U$(3) + STR$(Total)
    I = I + K
END SUB
