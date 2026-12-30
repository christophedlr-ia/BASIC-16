' conditions that call the program, steps with them, what ends a call
DEFINT A-Z
DECLARE SUB CTRLBRK ()
DECLARE FUNCTION Prime (N)
DECLARE FUNCTION Endless (N)
DECLARE FUNCTION Quits (N)
DECLARE FUNCTION Fails (N)
DECLARE SUB Outer (N)
DIM SHARED Tally
FOR I = 2 TO 30
    S$ = S$ + CHR$(64 + I)
    J = J + I
NEXT
PRINT J; LEN(S$); Tally
FOR I = 1 TO 3
    Outer I
NEXT
PRINT "last"
END
FUNCTION Prime (N)
    Tally = Tally + 1
    W$ = STRING$(N, "p")
    FOR K = 2 TO N - 1
        IF N MOD K = 0 THEN Prime = 0: EXIT FUNCTION
    NEXT
    Prime = -1
END FUNCTION
FUNCTION Endless (N)
    Z$ = "endless"
    CTRLBRK
    DO
        N = N + 1
    LOOP
END FUNCTION
FUNCTION Quits (N)
    IF N = 2 THEN PRINT "quits": END
END FUNCTION
FUNCTION Fails (N)
    V$ = "v" + STR$(N)
    ERROR 100
END FUNCTION
SUB Outer (N)
    A$ = "outer"
    X = Prime(N + 4)
    X = X + 1
    PRINT A$; X
END SUB
