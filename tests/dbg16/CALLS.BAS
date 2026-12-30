' procedures, methods and properties called from the debugger
DEFINT A-Z
TYPE Spot
    X AS INTEGER
    Y AS LONG
END TYPE
CLASS Shape
    PUBLIC Title AS STRING
    PRIVATE Wide AS LONG
    OVERRIDABLE FUNCTION Area& ()
        Area& = Wide * 2
    END FUNCTION
    PROPERTY Size AS LONG
        GET
            Size = Wide
        END GET
        SET (V AS LONG)
            IF V < 0 THEN ERROR 5
            Wide = V
        END SET
    END PROPERTY
    FUNCTION Both$ (A$)
        Both$ = Title + A$
        PRINT "in Both$"
    END FUNCTION
    SUB FINALIZE
        PRINT "end of "; Title
    END SUB
END CLASS
CLASS Square
    INHERITS Shape
    PUBLIC Twin AS Shape
    OVERRIDES FUNCTION Area& ()
        Area& = Size * Size
        PRINT "square"
    END FUNCTION
END CLASS
DECLARE FUNCTION Move (P AS Spot, BYVAL N) AS Spot
DECLARE FUNCTION Make (N$) AS Square
DECLARE FUNCTION Same (S AS Shape) AS Shape
DECLARE FUNCTION Older (BYVAL S AS Shape) AS LONG
DECLARE FUNCTION Bad$ (N, S$)
DECLARE FUNCTION Tried$ (N)
DECLARE FUNCTION Local1$ (N)
DECLARE FUNCTION Forever ()
DECLARE SUB Bump (N, L&, T$, D#)
DECLARE SUB Swap2 (S AS Shape, Q AS Spot, BYVAL R AS Spot, A$())
DECLARE SUB Leave ()
DECLARE FUNCTION Sums& (A&(), K)
ON ERROR GOTO Handler
DIM M&(2 TO 3, -1 TO 1)
M&(2, -1) = 5: M&(3, 1) = 70000: M&(2, 1) = 9
DIM P AS Spot, S AS Shape, Q AS Square, T$(3), E AS Shape
REM $DYNAMIC
DIM Far1#(3)
SET Q = NEW Square: Q.Title = "Q": Q.Size = 5
SET S = Q
T$(1) = "one": P.X = 1: P.Y = 2: N = 7: A$ = "abc": L& = 5
F& = FRE("")
STOP
IF NOT E IS NOTHING THEN PRINT E.Title
PRINT N; L&; A$; Far1#(2); P.X; P.Y; Q.Size; T$(1); T$(2); FRE("") - F&
L& = Older(S)
PRINT "end"; Sums&(M&(), 1)
END
Handler:
PRINT "handler"; ERR
RESUME NEXT
FUNCTION Move (P AS Spot, BYVAL N) AS Spot
    Move.X = P.X + N
    Move.Y = P.Y * N
END FUNCTION
FUNCTION Make (N$) AS Square
    DIM M AS NEW Square
    M.Title = N$
    M.Size = LEN(N$)
    SET Make = M
END FUNCTION
FUNCTION Same (S AS Shape) AS Shape
    SET Same = S
END FUNCTION
FUNCTION Older (BYVAL S AS Shape) AS LONG
    Older = S.Size + 1
    K$ = "local"
END FUNCTION
FUNCTION Bad$ (N, S$)
    DIM W$(2), O AS NEW Shape
    O.Title = "local object"
    W$(1) = STRING$(50, "w")
    U$ = S$ + "u"
    IF N > 0 THEN
        Bad$ = Bad$(N - 1, U$ + "v")
    ELSE
        ERROR 7
    END IF
END FUNCTION
FUNCTION Tried$ (N)
    TRY
        Tried$ = Bad$(N, "x")
    CATCH
        Tried$ = "caught" + STR$(ERR)
    END TRY
END FUNCTION
FUNCTION Local1$ (N)
    ON LOCAL ERROR GOTO Here
    Local1$ = Bad$(N, "x")
    EXIT FUNCTION
Here:
    Local1$ = "local" + STR$(ERR)
    RESUME NEXT
END FUNCTION
FUNCTION Forever
    STOP
END FUNCTION
SUB Bump (N, L&, T$, D#)
    N = N + 1
    L& = L& + 1
    T$ = T$ + "!"
    D# = D# + 1.5
END SUB
SUB Swap2 (S AS Shape, Q AS Spot, BYVAL R AS Spot, A$())
    SET S = NEW Shape
    S.Title = "new"
    Q.X = Q.X + 1
    R.X = 100
    A$(2) = A$(1) + "2"
END SUB
SUB Leave
    PRINT "leaving"
    END
END SUB
FUNCTION Sums& (A&(), K)
    IF K = 1 THEN Sums& = A&(2, -1) + A&(3, 1) ELSE Sums& = UBOUND(A&, 2) + A&(2, 1)
END FUNCTION
