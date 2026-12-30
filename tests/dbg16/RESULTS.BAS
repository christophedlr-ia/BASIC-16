' finish: a FUNCTION left by an error, by EXIT FUNCTION, stopped on its way
DECLARE FUNCTION Risky% (N%)
ON ERROR GOTO Handler
PRINT Risky%(1)
PRINT Risky%(2)
PRINT Risky%(3)
PRINT Risky%(4)
END
Handler:
PRINT "handler"; ERR
RESUME NEXT
FUNCTION Risky% (N%)
    Risky% = N%
    IF N% = 1 THEN EXIT FUNCTION
    IF N% = 2 THEN ERROR 5
    IF N% = 3 THEN STOP
    GOSUB Inner
    EXIT FUNCTION
Inner:
    Risky% = 40
    RETURN
END FUNCTION
