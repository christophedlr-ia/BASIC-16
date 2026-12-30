' next and finish: recursion, GOSUB, loops in what is called
DECLARE FUNCTION Fact& (N AS INTEGER)
DECLARE SUB Busy (T AS LONG)
DECLARE SUB Even (N AS INTEGER)
DECLARE SUB Odd (N AS INTEGER)
DIM SHARED Total AS LONG
PRINT Fact&(4)
GOSUB Part
Busy Total
PRINT "total"; Total
Even 3
FOR I% = 1 TO 2
    IF I% = 2 THEN GOTO Out1
NEXT
Out1:
X! = 1.5
X! = X! * 2: PRINT X!
END
Part:
PRINT "part"
GOSUB Inner
RETURN
Inner:
PRINT "inner"
RETURN

FUNCTION Fact& (N AS INTEGER)
    IF N <= 1 THEN
        Fact& = 1
    ELSE
        F& = Fact&(N - 1)
        Fact& = F& * N
    END IF
END FUNCTION

SUB Busy (T AS LONG)
    FOR I% = 1 TO 20000
        T = T + 1
    NEXT
END SUB

SUB Even (N AS INTEGER)
    PRINT "even"; N
    IF N > 0 THEN Odd N - 1
    PRINT "even end"; N
END SUB

SUB Odd (N AS INTEGER)
    PRINT "odd"; N
    IF N > 0 THEN Even N - 1
    PRINT "odd end"; N
END SUB
