DEFINT A-Z
TYPE R
 a AS STRING * 6
END TYPE
DIM r AS R
READ n: DIM w$(n): FOR i = 1 TO n: READ w$(i): NEXT
FOR i = 1 TO n: FOR j = 1 TO n: PRINT MID$("<=>", TEXTCOMP(w$(i), w$(j)) + 2, 1); : NEXT: PRINT " "; w$(i): NEXT
OPEN "MT.MDB" FOR ISAM R "T" AS 1: CREATEINDEX 1, "I", 0, "a": SETINDEX 1, "I"
FOR i = 1 TO n: r.a = w$(i): INSERT 1, r: NEXT: MOVEFIRST 1: DO UNTIL EOF(1): RETRIEVE 1, r: PRINT RTRIM$(r.a); "|"; : MOVENEXT 1: LOOP: PRINT
SEEKEQ 1, "EA": RETRIEVE 1, r: PRINT r.a
SEEKEQ 1, "ea" + CHR$(0): PRINT EOF(1); : SEEKEQ 1, "ea  ": PRINT EOF(1); : SEEKEQ 1, "eaaaaaaaaaa": PRINT EOF(1)
IF TEXTCOMP("a" + CHR$(0), "a") THEN PRINT "nul counts"
PRINT TEXTCOMP(CHR$(0), ""); TEXTCOMP(CHR$(0), " "); TEXTCOMP("a" + CHR$(1), "a "); TEXTCOMP("a  b", "a b"); TEXTCOMP(" ", "")
END
DATA 22,"ea","‚a","eb","‚b","EA","Ea","ae","‘","aeb","‘b","aea","‘a","ad","af","ss","á","ssa","áa","st","a b","ab","ea a"
