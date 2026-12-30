' with QBX's runtime: the same commands, but errors end the program
DECLARE SUB Show (N%)
DECLARE FUNCTION Twice# (V#)
PRINT "start"
Show 1
X# = Twice#(2.5#)
GOSUB Part
STOP
PRINT "after stop"; X#
ERROR 5
END
Part:
PRINT "part"
RETURN
SUB Show (N%)
    PRINT "show"; N%
    IF N% < 3 THEN Show N% + 1
END SUB
FUNCTION Twice# (V#)
    Twice# = V# * 2
END FUNCTION
