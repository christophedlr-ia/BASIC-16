' watched expressions, conditions, displays
DEFINT A-Z
DECLARE SUB Work (N, S$)
DECLARE FUNCTION Deep& (N)
DIM SHARED Total AS LONG, Log$, Many(5) AS LONG
CONST Limit = 40
FOR I = 1 TO 20
    Total = Total + I
    IF I MOD 5 = 0 THEN Log$ = Log$ + CHR$(64 + I)
NEXT
PRINT Total; Log$
Work 3, Log$
Work 4, Log$
FOR I = 1 TO 5
    Many(I) = Deep&(I)
NEXT
PRINT Many(5); Log$
REDIM Late$(2)
Late$(1) = "late"
PRINT "end"
END
SUB Work (N, S$)
    DIM Count AS INTEGER, Text$
    FOR K = 1 TO N
        Count = Count + K
        Text$ = Text$ + "."
    NEXT
    S$ = Text$
    Total = Total - Count
END SUB
FUNCTION Deep& (N)
    IF N > 0 THEN
        X = N * 2
        Deep& = Deep&(N - 1) + X
        X = 0
    END IF
END FUNCTION
