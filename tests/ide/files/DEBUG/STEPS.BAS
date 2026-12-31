' a program to stop, step by step
DECLARE SUB Show (N%, Name$)
DECLARE FUNCTION Fact& (N%)
DIM Tb%(1 TO 3)
Total& = 0
FOR I% = 1 TO 3
    Tb%(I%) = I% * 10
    Total& = Total& + Fact&(I%)
NEXT
A$ = "text": B$ = A$ + "!"
Show 2, B$
ON ERROR GOTO Trap
ERROR 11
ON ERROR GOTO 0
PRINT "before the error"
OPEN "NOFILE" FOR INPUT AS #1
PRINT "never here"
END
Trap:
    RESUME NEXT

FUNCTION Fact& (N%)
    IF N% < 2 THEN
        Fact& = 1
    ELSE
        Fact& = N% * Fact&(N% - 1)
    END IF
END FUNCTION

SUB Show (N%, Name$)
    PRINT N%; Name$
END SUB
