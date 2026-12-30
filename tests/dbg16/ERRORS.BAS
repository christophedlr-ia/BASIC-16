' errors: trapped, in TRY, not trapped; STOP; running again
DECLARE SUB Risky (N AS INTEGER)
ON ERROR GOTO Handler
PRINT "before"
ERROR 53
PRINT "after"
ON ERROR GOTO 0
TRY
    Risky 1
CATCH
    PRINT "caught"; ERR
END TRY
STOP
PRINT "after stop"
Risky 2
PRINT "never"
END
Handler:
PRINT "handler"; ERR
RESUME NEXT

SUB Risky (N AS INTEGER)
    DIM A AS INTEGER: A = N
    PRINT "risky"; N
    IF N = 1 THEN ERROR 9
    PRINT 10 \ (N - 2)
END SUB
