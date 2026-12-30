' expressions, conditions and watches with QBX's runtime
DECLARE FUNCTION Twice& (N%)
DIM M%(3)
REDIM W$(2)
A$ = "one": D# = 2.5
FOR I% = 1 TO 3
    M%(I%) = I% * I%
    A$ = A$ + CHR$(48 + I%)
    W$(1) = A$
    T& = T& + Twice&(I%)
NEXT
PRINT A$; T&; D#; W$(2)
END
FUNCTION Twice& (N%)
    X% = N%
    Twice& = X% + N%
END FUNCTION
