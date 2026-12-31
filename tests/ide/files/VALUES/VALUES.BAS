' values to look at and to change
TYPE Spot
    X AS INTEGER
    Title AS STRING * 4
END TYPE
DECLARE FUNCTION Twice% (N%)
DECLARE SUB Deep (Level%)
DIM SHARED Count%
DIM P(2) AS Spot
P(1).X = 5
P(1).Title = "one"
Long$ = STRING$(60, "a") + STRING$(60, "b")
FOR I% = 1 TO 20
    Sum& = Sum& + I%
NEXT
Deep 2
SCREEN 12
CIRCLE (320, 240), 100, 4
PRINT "graphics"; Sum&
Sum& = Twice%(4)
LOCATE 5, 5: PRINT "more"
END

SUB Deep (Level%)
    Here% = Level% * 100
    IF Level% THEN Deep Level% - 1
    Count% = Count% + 1
END SUB

FUNCTION Twice% (N%)
    Count% = Count% + 1
    Twice% = N% * 2
END FUNCTION
