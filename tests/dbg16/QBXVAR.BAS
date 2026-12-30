' variables with QBX's runtime
DECLARE FUNCTION Join$ (A$, N%)
DIM S AS STRING * 4, W$(2)
REDIM D#(1 TO 2)
A$ = "one": D#(2) = 2.5: S = "four": W$(1) = "w"
PRINT Join$(A$, 2)
PRINT A$; "/"; W$(1); "/"; W$(2); "/"; S; D#(1)
END
FUNCTION Join$ (A$, N%)
    T$ = A$ + STR$(N%)
    IF N% THEN T$ = Join$(T$, N% - 1)
    Join$ = T$
END FUNCTION
