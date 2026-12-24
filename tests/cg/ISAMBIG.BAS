DEFINT A-Z
' many records, random changes, checked against an array
TYPE R
 k AS LONG
 nm AS STRING * 20
 fill AS STRING * 700
END TYPE
CONST M = 600
DIM r AS R, v(M) AS LONG, up(M)
OPEN "VBIG.MDB" FOR ISAM R "T" AS 1
CREATEINDEX 1, "K", 1, "k": CREATEINDEX 1, "N", 0, "nm"
s& = 12345
FOR i = 1 TO M: GOSUB Rand: v(i) = (s& AND 1023) * 2048& + i: r.k = v(i): r.nm = "n" + STR$(s& AND 63): r.fill = STR$(v(i)): INSERT 1, r: up(i) = 1: NEXT
GOSUB Check
SETINDEX 1, "K"
FOR j = 1 TO 400: GOSUB Rand: i = 1 + (s& AND 511)
 IF up(i) THEN
  SEEKEQ 1, v(i): RETRIEVE 1, r: IF VAL(r.fill) <> v(i) THEN PRINT "bad"; i
  IF s& AND 4096 THEN
   DELETE 1: up(i) = 0
  ELSE
   GOSUB Rand: v(i) = (s& AND 1023) * 2048& + i: r.k = v(i): r.nm = "u" + STR$(s& AND 63): r.fill = STR$(v(i)): UPDATE 1, r
  END IF
 END IF
NEXT
GOSUB Check
GOSUB Check
CLOSE : OPEN "VBIG.MDB" FOR ISAM R "T" AS 1: GOSUB Check
CLOSE
END
Rand: s& = (s& * 241& + 7) AND &H7FFFF: RETURN
Check: n = 0: FOR i = 1 TO M: n = n + up(i): NEXT: PRINT "live"; n; LOF(1);
SETINDEX 1, "K": p& = -1: c = 0: x& = 0
DO UNTIL EOF(1): RETRIEVE 1, r: IF r.k <= p& THEN PRINT "order"; r.k
p& = r.k: c = c + 1: i = r.k AND 2047: IF v(i) <> r.k OR up(i) = 0 THEN PRINT "wrong"; r.k
x& = (x& + r.k) AND &HFFFFFF: MOVENEXT 1: LOOP: PRINT c; x&;
SETINDEX 1, "N": p$ = "": c = 0
DO UNTIL EOF(1): RETRIEVE 1, r: IF TEXTCOMP(p$, r.nm) > 0 THEN PRINT "name order"
p$ = r.nm: c = c + 1: MOVENEXT 1: LOOP: PRINT c;
MOVELAST 1: c = 0: DO UNTIL BOF(1): c = c + 1: MOVEPREVIOUS 1: LOOP: PRINT c
SETINDEX 1, "K": RETURN
