' Quick Library made from a whole library of QBX
DECLARE FUNCTION FV# (BYVAL r#, BYVAL n#, BYVAL p#, BYVAL v#, BYVAL t%, status%)
DECLARE FUNCTION Pmt# (BYVAL r#, BYVAL n#, BYVAL v#, BYVAL f#, BYVAL t%, status%)
DIM st AS INTEGER
OPEN "RES" FOR OUTPUT AS #1
PRINT #1, USING "######.####"; FV#(.01#, 12#, -100#, 0#, 0, st)
PRINT #1, st
PRINT #1, USING "######.####"; Pmt#(.01#, 36#, 5000#, 0#, 0, st)
CLOSE
SYSTEM
