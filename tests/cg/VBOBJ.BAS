' Classes: array and record fields, objects as arguments and results
TYPE Pt
  X AS INTEGER
  Y AS SINGLE
  N AS STRING * 4
END TYPE
CLASS Item
  PUBLIC Id AS INTEGER, Txt AS STRING
  SUB NEW (i AS INTEGER)
    Id = i
    Txt = "item" + STR$(i)
  END SUB
END CLASS
CLASS Bag
  PRIVATE items() AS Item, cnt AS INTEGER, grid(1 TO 2, 0 TO 3) AS DOUBLE
  PUBLIC P AS Pt, Ps(2) AS Pt, F AS STRING * 6
  PUBLIC D#, L&, S!
  SUB NEW
    REDIM items(1 TO 2) AS Item
    P.X = 11: P.Y = 2.5: P.N = "pt"
  END SUB
  SUB Add (it AS Item)
    IF cnt = UBOUND(items) THEN
      DIM old(1 TO 50) AS Item, i AS INTEGER
      FOR i = 1 TO cnt: old(i) = items(i): NEXT i
      REDIM items(1 TO cnt * 2) AS Item
      FOR i = 1 TO cnt: items(i) = old(i): NEXT i
    END IF
    cnt = cnt + 1
    items(cnt) = it
  END SUB
  FUNCTION First () AS Item
    First = items(1)
  END FUNCTION
  FUNCTION Me2 () AS Bag
    Me2 = ME
  END FUNCTION
  PROPERTY Cell (r AS INTEGER, c AS INTEGER) AS DOUBLE
    GET
      Cell = grid(r, c)
    END GET
    SET (v AS DOUBLE)
      grid(r, c) = v
    END SET
  END PROPERTY
  SUB Walk
    FOR L& = 1 TO 3: PRINT L&; : NEXT L&
    PRINT L&
  END SUB
  READONLY PROPERTY Count AS INTEGER
    GET
      Count = cnt
    END GET
  END PROPERTY
  READONLY PROPERTY Item (i AS INTEGER) AS Item
    GET
      IF i < 1 OR i > cnt THEN EXIT PROPERTY
      Item = items(i)
    END GET
  END PROPERTY
END CLASS
DECLARE FUNCTION Make (n AS INTEGER) AS Item
DECLARE SUB Swp (a AS Item, b AS Item)
DECLARE SUB ByV (BYVAL a AS Item)
DECLARE SUB Nums (a AS INTEGER, b AS SINGLE, c AS STRING, d AS DOUBLE)

DIM b AS NEW Bag, i AS INTEGER, x AS Item, y AS Item
DIM m0 AS LONG, k AS INTEGER, q AS Pt
FOR i = 1 TO 5
  b.Add NEW Item((i))
NEXT i
PRINT b.Count; b.Item(5).Txt; b.Item(9) IS NOTHING; b.First.Id
b.Cell(2, 3) = 1.5
b.Cell(1, 0) = b.Cell(2, 3) * 4 + b.Me2.Count
PRINT b.Cell(1, 0); b.Cell(2, 3); b.Me2.Me2.Item(2).Txt
PRINT b.P.X; b.P.Y; b.P.N; "|"
q = b.P: q.X = 99
b.Ps(1) = q
b.Ps(2).Y = b.Ps(1).Y + 1
PRINT b.Ps(1).X; b.Ps(2).Y; b.Ps(0).X
b.F = "abcdefgh": PRINT b.F; LEN(b.F)
b.D# = 1 / 3: b.L& = 70000: b.S! = .5
PRINT b.D#; b.L& + 1; b.S! * b.L&
x = Make(3): y = Make(4)
Swp x, y
PRINT x.Id; y.Id; Make(8).Txt
ByV x
PRINT x.Id
Nums x.Id, b.P.Y, x.Txt, b.D#
PRINT x.Id; b.P.Y; x.Txt; b.D#
Nums b.Ps(1).X, b.Ps(1).Y, b.Item(1).Txt, b.Cell(2, 3)
PRINT b.Ps(1).X; b.Ps(1).Y; b.Item(1).Txt; b.Cell(2, 3)
b.Walk
SWAP x.Id, y.Id: PRINT x.Id; y.Id
LSET b.F = "zz": MID$(x.Txt, 1, 1) = "I": PRINT b.F; "|"; x.Txt
READ x.Id, x.Txt: PRINT x.Id; x.Txt
IF x.Id > 40 AND x IS y = 0 THEN PRINT "cond"
SELECT CASE x.Id: CASE 42: PRINT "sel": END SELECT
' dynamic array of objects as an argument, by reference
REDIM z(1 TO 2) AS Item
z(1) = x: z(2) = y
Swp z(1), z(2)
PRINT z(1).Id; z(2).Id
' nothing is lost
FOR k = 1 TO 2
  IF k = 2 THEN m0 = FRE("")
  FOR i = 1 TO 300
    x = Make((i)): Swp x, y: ByV x
    b = NEW Bag: b.Add x: b.Add NEW Item(3): b.Cell(1, 1) = i
    IF b.Me2.Item(1).Id <> x.Id THEN PRINT "?"
  NEXT i
NEXT k
PRINT ABS(m0 - FRE("")) < 50
' errors
ON ERROR GOTO trap
x = NOTHING
PRINT x.Id
x.Txt = "a"
b.Item(20).Id = 4
PRINT b.Item(20).Txt
PRINT "done"
END
trap: PRINT "error"; ERR
RESUME NEXT
DATA 42, forty two

FUNCTION Make (n AS INTEGER) AS Item
  Make = NEW Item(n)
  Make.Txt = Make.Txt + "!"
END FUNCTION
SUB Swp (a AS Item, b AS Item)
  DIM t AS Item
  t = a: a = b: b = t
END SUB
SUB ByV (BYVAL a AS Item)
  a = NEW Item(77)
END SUB
SUB Nums (a AS INTEGER, b AS SINGLE, c AS STRING, d AS DOUBLE)
  a = a + 1: b = b + 1: c = c + "+": d = d + 1
END SUB
