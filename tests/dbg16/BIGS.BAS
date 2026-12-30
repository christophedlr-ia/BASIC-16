' variables: an array over 64 KB (/AH), the string space full, a recursion
DECLARE FUNCTION Deep% (N%)
REM $DYNAMIC
DIM Huge&(20000), Two%(1 TO 3, 2)
Huge&(20000) = 123456: Huge&(16384) = 5: Two%(3, 1) = 31
A$ = STRING$(30000, "a")
PRINT "ready"
B$ = "b"
PRINT Huge&(17000); LEN(A$); LEN(B$); Two%(3, 1); Two%(2, 2)
PRINT Deep%(3)
DIM Fill$(200)
ON ERROR GOTO Full
FOR I% = 0 TO 200: Fill$(I%) = SPACE$(1000): NEXT
END
Full:
PRINT "full"; ERR
RESUME Out1
Out1:
PRINT LEN(A$)
FUNCTION Deep% (N%)
    IF N% THEN Deep% = Deep%(N% - 1) + 1
END FUNCTION
