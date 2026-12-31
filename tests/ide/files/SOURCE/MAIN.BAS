'$INCLUDE: 'ANIMAL.BI'
DIM SHARED Total AS LONG, Names$(1 TO 10)
CONST Most = 10
TYPE Place
    Row AS INTEGER
    Col AS INTEGER
END TYPE
print "not touched":x=1
END

SUB Show (Text$)
    PRINT Text$
END SUB

FUNCTION Twice& (N%)
    Twice& = N% * 2
END FUNCTION
