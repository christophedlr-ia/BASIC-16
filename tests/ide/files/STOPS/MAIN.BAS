'$INCLUDE: 'PET.BI'
DECLARE SUB Tell (P AS Pet)
DIM Rex AS Pet
CHDIR "SUB"
Rex = NEW Pet
Rex.Nick = "Rex"
Rex.Grow 7
Tell Rex
OPEN "HERE.TXT" FOR OUTPUT AS #1
PRINT #1, "in SUB"
CLOSE #1
