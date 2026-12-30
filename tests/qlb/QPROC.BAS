DEFINT A-Z
TYPE Rec
  nm AS STRING * 8
  v AS LONG
  d AS DOUBLE
END TYPE
DECLARE SUB Show (h, a$, n)
DECLARE FUNCTION Twice& (x&)
DECLARE FUNCTION Rev$ (a$)
DECLARE SUB Fill (a() AS LONG, s$())
DECLARE SUB SetRec (r AS Rec, k)
DECLARE FUNCTION Mean# (a() AS LONG)
DECLARE SUB Fails (n)
COMMON SHARED total AS LONG, nm$
COMMON SHARED /blk/ b1 AS INTEGER, b2 AS SINGLE
DIM a(1 TO 4) AS LONG, s$(1 TO 4), r AS Rec
ON ERROR GOTO Trap
OPEN "RES" FOR OUTPUT AS #1
n = 21
CALL Show(1, "World", n)
CALL Show(1, "again" + STR$(n), n)
PRINT #1, n; Twice&(100000)
total = 5: nm$ = "x": b1 = 7: b2 = 10
PRINT #1, Rev$("abcdef"); Rev$(""); nm$
Fill a(), s$()
FOR i = 1 TO 4: PRINT #1, a(i); s$(i): NEXT
PRINT #1, total; b1; b2; Mean#(a())
r.v = 1000
SetRec r, 16
PRINT #1, r.nm; r.v; r.d
Fails 77
PRINT #1, "end"
CLOSE
SYSTEM
Trap:
PRINT #1, "error"; ERR
RESUME NEXT
