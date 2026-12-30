' VB functions: AS type, records as results and arguments, BYVAL strings
DEFINT A-Z
TYPE Pt
  x AS INTEGER
  y AS LONG
END TYPE
TYPE Person
  nm AS STRING * 7
  age AS INTEGER
  pay AS DOUBLE
  cy AS CURRENCY
  p AS Pt
END TYPE
DECLARE FUNCTION Twice (n AS LONG) AS LONG
DECLARE FUNCTION Half (n) AS DOUBLE
DECLARE FUNCTION Cost (n) AS CURRENCY
DECLARE FUNCTION Sng (n) AS SINGLE
DECLARE FUNCTION Greet (BYVAL who AS STRING, n) AS STRING
DECLARE FUNCTION MakePt (x, y AS LONG) AS Pt
DECLARE FUNCTION AddPt (a AS Pt, b AS Pt) AS Pt
DECLARE FUNCTION Origin AS Pt
DECLARE FUNCTION Make (nm AS STRING, age) AS Person
DECLARE FUNCTION Older (BYVAL q AS Person, n) AS Person
DECLARE FUNCTION Sum (n) AS Pt
DECLARE FUNCTION Counter () AS Pt
DECLARE FUNCTION Maybe (n) AS DOUBLE
DECLARE FUNCTION Fact (n) AS DOUBLE
DECLARE SUB Show (q AS Person)
DECLARE SUB ShowPt (t$, p AS Pt)
DECLARE SUB Bump (n AS LONG)
DECLARE SUB Inside ()
DIM a AS Person, b AS Person, p AS Pt
DIM t(3) AS Pt

PRINT Twice(21); Twice&(100000); Half(5); Cost(3); Sng(3)
w$ = "Ann"
PRINT Greet(w$, 2); Greet("Bob" + "by", 1); w$
p = MakePt(3, 70000)
ShowPt "p", p
ShowPt "expr", MakePt(1, 2)
ShowPt "nested", AddPt(MakePt(1, 2), AddPt(p, MakePt(10, 20)))
PRINT MakePt(5, 6).x + MakePt(7, 8).y * 2; Origin.x; Origin().y
p = AddPt(p, p)
ShowPt "self", p
a = Make("Charles", 40)
Show a
b = Older(a, 5)
Show a
Show b
Show Older(Make("Al", 1), 2)
PRINT Make("Dora", 7).nm; "|"; LEN(Make("Eve", 1).nm); Make("F", 9).pay + 1; Make("G", 2).cy
PRINT Make("H", 3).p.y; Half(Make("I", 6).age)
FOR i = 0 TO 3: t(i) = MakePt(i, i * 100000): NEXT
t(2) = AddPt(t(1), t(3))
FOR i = 0 TO 3: ShowPt "t", t(i): NEXT
ShowPt "sum", Sum(10)
ShowPt "c", Counter
ShowPt "c", Counter()
FOR i = 1 TO 3: PRINT Maybe(i); : NEXT
PRINT Fact(10)
IF Origin.x = 0 AND MakePt(1, 5).y > 4 THEN PRINT "yes"
nm$ = Make("Zoe", 3).nm
PRINT nm$; "|"
Inside
END

FUNCTION Twice (n AS LONG) AS LONG
  Twice = n * 2
END FUNCTION

FUNCTION Half (n) AS DOUBLE
  Half = n / 2
END FUNCTION

FUNCTION Cost (n) AS CURRENCY
  Cost = n * 1.25
END FUNCTION

FUNCTION Sng (n) AS SINGLE
  Sng = n + .5
END FUNCTION

FUNCTION Greet (BYVAL who AS STRING, n) AS STRING
  IF n > 1 THEN who = who + "/" + who
  Greet = "[" + who + "]"
  who = "changed"
END FUNCTION

FUNCTION MakePt (x, y AS LONG) AS Pt
  MakePt.x = x
  MakePt.y = y
END FUNCTION

FUNCTION AddPt (a AS Pt, b AS Pt) AS Pt
  DIM r AS Pt
  r.x = a.x + b.x
  r.y = a.y + b.y
  AddPt = r
END FUNCTION

FUNCTION Origin AS Pt
END FUNCTION

FUNCTION Make (nm AS STRING, age) AS Person
  Make.nm = nm
  Make.age = age
  Make.pay = age * 1.5
  Make.cy = Make.pay + .25
  Make.p = MakePt(age, 1000)
  Make.p.y = Make.p.y + 1
  Bump Make.p.y
  FOR k = 1 TO 2: Make.p.x = Make.p.x + k: NEXT
END FUNCTION

FUNCTION Older (BYVAL q AS Person, n) AS Person
  q.age = q.age + n
  q.nm = "old"
  Older = q
END FUNCTION

FUNCTION Sum (n) AS Pt
  IF n = 0 THEN EXIT FUNCTION
  Sum = AddPt(Sum(n - 1), MakePt(n, n * 1000&))
END FUNCTION

FUNCTION Counter AS Pt STATIC
  c = c + 1
  Counter.x = c
END FUNCTION

FUNCTION Maybe (n) AS DOUBLE
  IF n = 1 THEN Maybe = 5
END FUNCTION

FUNCTION Fact (n) AS DOUBLE
  IF n < 2 THEN Fact = 1 ELSE Fact = n * Fact(n - 1)
END FUNCTION

SUB Show (q AS Person)
  PRINT q.nm; "|"; q.age; q.pay; q.cy; q.p.x; q.p.y
END SUB

SUB ShowPt (t$, p AS Pt)
  PRINT t$; p.x; p.y
END SUB

SUB Bump (n AS LONG)
  n = n + 1
END SUB

SUB Inside
  DIM l AS Person, d(1 TO 2) AS Person
  l = Older(Make("In", 1), 1)
  Show l
  d(2) = Older(l, 10)
  Show Older(d(2), 100)
  Show d(2)
  v$ = Greet(d(2).nm, 1) + Greet(l.nm, 2)
  PRINT v$; d(2).nm; AddPt(l.p, d(2).p).x * 2.5
END SUB
