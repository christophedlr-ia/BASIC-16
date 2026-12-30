' writes what it was given; leaves a graphics screen
SCREEN 13
LINE (0, 0)-(319, 199), 4, BF
OPEN "RES" FOR OUTPUT AS #1
PRINT #1, "run with ["; COMMAND$; "]"
CLOSE #1
