' Classes: fields, methods, properties, references
CLASS Account
  PRIVATE total AS CURRENCY
  PUBLIC Owner AS STRING
  DIM lines(1 TO 3) AS STRING, n AS INTEGER

  SUB NEW (who AS STRING, start AS CURRENCY)
    Owner = who
    total = start
    Note "open"
  END SUB

  SUB Deposit (x AS CURRENCY)
    IF x <= 0 THEN EXIT SUB
    total = total + x
    Note "dep" + STR$(x)
  END SUB

  PRIVATE SUB Note (t AS STRING)
    IF n < 3 THEN n = n + 1: lines(n) = t
  END SUB

  FUNCTION History () AS STRING
    DIM i AS INTEGER, s AS STRING
    FOR i = 1 TO n
      s = s + lines(i) + ";"
    NEXT i
    History = s
  END FUNCTION

  READONLY PROPERTY Balance AS CURRENCY
    GET
      Balance = total
    END GET
  END PROPERTY

  PROPERTY Title AS STRING
    GET
      Title = UCASE$(Owner)
    END GET
    SET (v AS STRING)
      ME.Owner = v
    END SET
  END PROPERTY

  SUB FINALIZE
    PRINT "bye "; Owner
  END SUB
END CLASS

CLASS Node
  PUBLIC Value AS INTEGER, Nxt AS Node
  SUB NEW (v AS INTEGER, n AS Node)
    Value = v
    Nxt = n
  END SUB
  FUNCTION Sum () AS LONG
    IF Nxt IS NOTHING THEN
      Sum = Value
    ELSE
      Sum = Value + Nxt.Sum
    END IF
  END FUNCTION
END CLASS

DIM a AS NEW Account("Ann", 10), b AS Account
a.Deposit 5
a.Deposit (2) * 3
CALL a.Deposit(-1)
PRINT a.Balance; a.Owner; " "; a.History
a.Title = "Zoe"
PRINT a.Title
SET b = a
PRINT b IS a; b IS NOTHING
a = NOTHING
PRINT a IS NOTHING; b.Owner
b = NEW Account("Bob", 1)
PRINT b.History()

DIM h AS Node, i AS INTEGER
FOR i = 1 TO 200
  h = NEW Node(i, h)
NEXT i
DIM p AS Node, tot AS LONG
p = h
DO UNTIL p IS NOTHING
  tot = tot + p.Value
  p = p.Nxt
LOOP
PRINT tot; h.Nxt.Nxt.Value
h.Nxt.Nxt.Value = 7
PRINT h.Nxt.Nxt.Value
h = NEW Node(1, NEW Node(2, NEW Node(3, NOTHING)))
PRINT h.Sum
h = NOTHING

DIM t(1 TO 3) AS Account
FOR i = 1 TO 3
  t(i) = NEW Account("T" + LTRIM$(STR$(i)), (i))
NEXT i
t(2).Deposit 40
PRINT t(2).Balance; t(1).Title
t(2) = NOTHING
ERASE t
CALL Work
b = NOTHING
END

SUB Work
  DIM w AS NEW Account("Local", 3)
  PRINT w.Balance
END SUB
