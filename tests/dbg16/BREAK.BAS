' Ctrl+Break and Ctrl+C: BREAKKEY calls INT 1Bh, as the keyboard does, CTRLC
' calls INT 23h, as DOS does
DECLARE SUB BreakKey CDECL ALIAS "BREAKKEY" ()
DECLARE SUB CtrlC CDECL ALIAS "CTRLC" ()
DECLARE SUB Other CDECL ALIAS "OTHER" ()
DECLARE SUB Work ()
PRINT "one"
CALL BreakKey
PRINT "two"
CALL CtrlC
PRINT "three"
Work
PRINT "four"
CALL Other
PRINT "five"
DO
    N% = N% + 1
    IF N% = 100 THEN CALL BreakKey
    IF N% > 1000 THEN EXIT DO
LOOP
PRINT "six"; N%
END

SUB Work
    FOR I% = 1 TO 3
        IF I% = 2 THEN CALL BreakKey
        PRINT "work"; I%
    NEXT
END SUB
