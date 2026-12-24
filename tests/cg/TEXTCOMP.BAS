DEFINT A-Z
TYPE R
 a AS INTEGER
END TYPE
ON ERROR GOTO H
DATA "a","B","a","A","a ","a","ab","a b","a-b","ab","‚","e","‚","f","","a","Z","[","z","{","1","a","_","a","'","a","ae","‘","á","ss","a","a!","10","9","A","b","‡","c","¤","n","¤","o"," a","a","co-op","coop","cop","co-op"
FOR i = 1 TO 24: READ a$, b$: PRINT a$; "/"; b$; TEXTCOMP(a$, b$): NEXT
' the order of all characters: rank = how many are smaller
FOR i = 0 TO 255: n = 0: m = 0: FOR j = 0 TO 255: k = TEXTCOMP(CHR$(i), CHR$(j)): n = n - (k > 0): m = m - (k = 0): NEXT: PRINT i; n; m; : IF i MOD 8 = 7 THEN PRINT
NEXT
PRINT TEXTCOMP(STRING$(300, "a"), STRING$(299, "a") + "b"); TEXTCOMP(STRING$(255, "a") + "b", STRING$(255, "a") + "c")
END
H: PRINT "err"; ERR; : RESUME NEXT
OPEN "Z" FOR ISAM R "T" AS 1
