' The result of a record FUNCTION as a variable; checked with /D
DEFINT A-Z
TYPE Item
  id AS INTEGER
  nm AS STRING * 5
  v AS SINGLE
END TYPE
DECLARE FUNCTION ReadItem () AS Item
DECLARE FUNCTION FromFile (n) AS Item
DECLARE FUNCTION Swapped (q AS Item) AS Item
DECLARE FUNCTION Count (n) AS Item
DECLARE FUNCTION Pick (a() AS Item, i) AS Item
DECLARE FUNCTION Glue (BYVAL a AS STRING, BYVAL b AS STRING) AS STRING
DECLARE SUB Clear1 (BYVAL s AS STRING, BYVAL n AS LONG, q AS Item)
DATA 1,one,1.5,2,two,2.5
DIM a AS Item, b AS Item
REDIM t(1 TO 3) AS Item
a = ReadItem
b = ReadItem
PRINT a.id; a.nm; a.v; b.id; b.nm; b.v
OPEN "VBRES.TMP" FOR RANDOM AS #1 LEN = LEN(a)
PUT #1, 1, a
PUT #1, 2, b
PRINT FromFile(2).nm; FromFile(1).id
CLOSE
KILL "VBRES.TMP"
a = Swapped(b)
PRINT a.id; a.nm; a.v; b.id; b.nm; b.v
PRINT Count(5).id; Count(3).v
t(2) = Pick(t(), 1)
t(3) = b
b = Pick(t(), 3)
PRINT Pick(t(), 3).nm; b.id; Pick(t(), t(3).id - 74).id
x$ = "x"
PRINT Glue(x$, x$ + "y"); Glue(b.nm, t(3).nm); x$
Clear1 x$, 70000, t(3)
Clear1 b.nm, 1, b
PRINT x$; b.nm; t(3).id; b.id
PRINT Glue(Glue("a", "b"), Glue("c", Count(2).nm))
END

FUNCTION ReadItem AS Item
  READ ReadItem.id, ReadItem.nm, ReadItem.v
END FUNCTION

FUNCTION FromFile (n) AS Item
  GET #1, n, FromFile
END FUNCTION

FUNCTION Swapped (q AS Item) AS Item
  Swapped = q
  Swapped.id = 77
  SWAP Swapped.id, q.id
  Swapped.nm = "swap"
  SWAP Swapped.nm, q.nm
END FUNCTION

FUNCTION Count (n) AS Item
  FOR i = 1 TO n
    Count.id = Count.id + i
    Count.v = Count.v + 1 / 4
  NEXT
  LSET Count.nm = "n" + STR$(n)
  IF Count.id > 14 THEN PRINT "big ";
END FUNCTION

FUNCTION Pick (a() AS Item, i) AS Item
  Pick = a(i)
END FUNCTION

FUNCTION Glue (BYVAL a AS STRING, BYVAL b AS STRING) AS STRING
  a = a + "+"
  b = a + b
  Glue = b
END FUNCTION

SUB Clear1 (BYVAL s AS STRING, BYVAL n AS LONG, q AS Item)
  s = ""
  n = n + 1
  q.id = n MOD 1000
END SUB
