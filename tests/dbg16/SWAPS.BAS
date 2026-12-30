' the program's screen and the debugger's: what is on it must survive
DEFINT A-Z
DECLARE FUNCTION Shown$ (R, C)
DECLARE FUNCTION Drawn ()
DIM Total AS LONG
COLOR 14, 1
CLS
LOCATE 5, 10: PRINT "first";
FOR I = 1 TO 3
    Total = Total + I
    Total = Total * 2
NEXT
PRINT "second";
S$ = Shown$(5, 10)
WIDTH 80, 43
LOCATE 43, 1: PRINT "bottom";
S$ = Shown$(43, 1)
SCREEN 12
Total = 1
LINE (10, 10)-(100, 50), 4, BF
Total = 2
Total = 3
PSET (200, 200), 9
N = POINT(50, 30) * 100 + POINT(200, 200)
LOCATE 3, 3: PRINT "text"
Total = 4
SCREEN 13
PALETTE 5, 63
PSET (5, 5), 5
Total = 5
N = POINT(5, 5)
SCREEN 0
WIDTH 80, 25
PRINT "last"
N = Drawn
Total = 6
END
FUNCTION Shown$ (R, C)
    FOR K = 0 TO 10
        T$ = T$ + CHR$(SCREEN(R, C + K))
    NEXT
    Shown$ = T$ + STR$(SCREEN(R, C, 1))
END FUNCTION
FUNCTION Drawn
    PRINT "from a call"
    Drawn = CSRLIN
END FUNCTION
