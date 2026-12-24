DEFINT A-Z
TYPE R
 id AS INTEGER
 nm AS STRING * 6
END TYPE
TYPE R2
 nm AS STRING * 6
 id AS INTEGER
END TYPE
TYPE R3
 id AS INTEGER
END TYPE
TYPE R4
 id AS LONG
 nm AS STRING * 6
END TYPE
TYPE R5
 id AS INTEGER
 nm AS STRING * 8
END TYPE
TYPE R6
 id AS INTEGER
 nm AS STRING * 6
 z AS LONG
END TYPE
TYPE R7
 id AS INTEGER
 zz AS STRING * 6
END TYPE
TYPE AD
 x AS INTEGER
 y AS INTEGER
END TYPE
TYPE K
 i AS INTEGER
 l AS LONG
 d AS DOUBLE
 c AS CURRENCY
 s AS STRING * 6
 n AS AD
 g AS STRING * 300
END TYPE
TYPE K2
 n AS AD
 i AS INTEGER
END TYPE
DIM r AS R, a2 AS R2, b AS R3, c AS R4, d5 AS R5, d6 AS R6, d7 AS R7, k AS K, k2 AS K2
ON ERROR GOTO H
OPEN "RA.MDB" FOR ISAM K "K" AS 1: FOR i = 1 TO 3: k.i = i: k.l = i: k.d = i: k.c = i: k.s = CHR$(48 + i): INSERT 1, k: NEXT
FOR j = 1 TO 5: cc$ = MID$("ildcs", j, 1): CREATEINDEX 1, "X" + cc$, 0, cc$: SETINDEX 1, "X" + cc$: PRINT cc$; ":";
SEEKEQ 1, 2: GOSUB P: SEEKEQ 1, 2&: GOSUB P: SEEKEQ 1, 2!: GOSUB P: SEEKEQ 1, 2#: GOSUB P: SEEKEQ 1, 2@: GOSUB P: SEEKEQ 1, "2": GOSUB P
v = 2: SEEKEQ 1, v: GOSUB P: v& = 2: SEEKEQ 1, v&: GOSUB P: v! = 2: SEEKEQ 1, v!: GOSUB P: v# = 2: SEEKEQ 1, v#: GOSUB P: v@ = 2: SEEKEQ 1, v@: GOSUB P: v$ = "2": SEEKEQ 1, v$: GOSUB P
v& = 70000: SEEKGE 1, v&: GOSUB P: v# = 1E+30: SEEKGE 1, v#: GOSUB P: v# = 1.5: SEEKGE 1, v#: GOSUB P: SEEKEQ 1, 2, 2: GOSUB P: PRINT
NEXT
CREATEINDEX 1, "M", 0, "i", "s", "d": SETINDEX 1, "M": PRINT "m:"; : SEEKGT 1, 2: GOSUB P: SEEKGT 1, 2, "2": GOSUB P: SEEKGT 1, 2, "2", 2#: GOSUB P: SEEKGT 1, 2, "1zzzzzzzzz": GOSUB P: SEEKGE 1, 2, "2     zz": GOSUB P
SEEKEQ 1, 2, "2     zz", 2#: GOSUB P: PRINT
k.i = 4: k.s = "abcdef": INSERT 1, k: SETINDEX 1, "Xs": SEEKEQ 1, "abcdefgh": GOSUB P: SEEKGT 1, "abcdefgh": GOSUB P: SEEKGE 1, "abcdefgh": GOSUB P: PRINT
CLOSE : KILL "RA.MDB": PRINT TEXTCOMP("na", "nb"); : READ n: FOR i = 1 TO n: READ x$, y$: PRINT TEXTCOMP(x$ + "a", y$ + "b"); TEXTCOMP(x$ + "b", y$ + "a"); : NEXT
PRINT TEXTCOMP(CHR$(130) + "a" + CHR$(138), "e" + CHR$(133) + "e"); TEXTCOMP("e" + CHR$(130), CHR$(130) + "e"); TEXTCOMP("a" + CHR$(130), "a" + CHR$(130) + "a")
END
P: IF EOF(1) THEN PRINT " eof"; ELSE k.i = 0: RETRIEVE 1, k: PRINT k.i;
RETURN
H: PRINT "err"; ERR; : RESUME NEXT
DATA 24,"†","a","Ö","a","É","a","Ñ","a","∆","a","Ü","a","ë","a","á","c","–","d","Ç","d","’","i","§","n","‰","o","õ","o","õ","z","Á","t","Á","z","Ï","y","ò","y","Å","u","°","i","·","s","·","t","–","e"
