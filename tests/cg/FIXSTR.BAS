' Fixed-length strings: variables, record elements, arrays, assignment
' (B$ASSN), values (B$LDFS), arguments (copied), SWAP (also of records),
' INPUT, READ, LINE INPUT, GET/PUT
DECLARE SUB Change (s$)
DECLARE SUB Show (s AS STRING)
TYPE Person
    id AS INTEGER
    nm AS STRING * 8
    tag AS STRING * 2
END TYPE
DIM a AS STRING * 5, b AS STRING * 3, v AS STRING, p AS Person
DIM t(3) AS STRING * 4, ps(2) AS Person, i AS INTEGER

PRINT ASC(a); LEN(a); LEN(p.nm); LEN(p)
a = "hello world"
b = a
v = a
PRINT "["; a; "]["; b; "]["; v; "]"
a = "hi"
PRINT "["; a; "]"; LEN(a)
a = v + "!"
PRINT "["; a; "]"
v = LEFT$(a, 2) + b
PRINT v; MID$(a, 2, 3); UCASE$(b); INSTR(a, "l"); RIGHT$(a, 2)
IF a = "hello" THEN PRINT "eq" ELSE PRINT "ne"
IF b < a THEN PRINT "lt" ELSE PRINT "ge"
p.id = 7: p.nm = "Ann": p.tag = "xyz"
PRINT p.id; "["; p.nm; "]["; p.tag; "]"
SELECT CASE p.tag
CASE "xy": PRINT "case xy"
CASE ELSE: PRINT "other"
END SELECT

' arrays
FOR i = 0 TO 3
    t(i) = STRING$(i + 1, 65 + i)
NEXT
FOR i = 0 TO 3: PRINT "["; t(i); "]";: NEXT: PRINT
SWAP t(0), t(3)
SWAP a, b
PRINT t(0); "/"; t(3); "/"; a; "/"; b
ps(1).nm = "Bob": ps(2) = p
PRINT ps(1).nm; ps(2).nm; ps(2).id
SWAP ps(1), ps(2)
PRINT "swapped "; ps(1).nm; ps(1).id; ps(2).nm; ps(2).id
SWAP p, ps(1)
PRINT p.nm; ps(1).id
n = 2
REDIM d(n) AS STRING * 3
d(1) = "dyn": d(2) = d(1) + "x"
PRINT d(1); d(2); LEN(d(2))

' arguments: copied, and copied back
Change a
Change t(i - 2)
Change p.nm
Change d(2)
Change ps(1).tag
PRINT a; "|"; t(2); "|"; p.nm; "|"; d(2); "|"; ps(1).tag
Show (a)
Show t(1)
CALL Inner

' INPUT, READ, LINE INPUT
INPUT a, t(1)
LINE INPUT p.nm
READ b, d(0)
PRINT a; "|"; t(1); "|"; p.nm; "|"; b; "|"; d(0)
DATA abcdef, "q"

' files
OPEN "FX.BIN" FOR BINARY AS #1
a = "12345": PUT #1, , a
PUT #1, , p
b = "": GET #1, 2, b
PRINT b
GET #1, 6, ps(0)
PRINT ps(0).id; ps(0).nm
CLOSE #1
KILL "FX.BIN"

SUB Change (s$)
    PRINT "<"; s$; ">";
    s$ = "*" + s$
END SUB

SUB Inner
    DIM l AS STRING * 3
    STATIC m AS STRING * 2
    PRINT ASC(l); "["; m; "]"
    l = "local": m = m + "m"
    PRINT l
END SUB

SUB Show (s AS STRING)
    PRINT "show "; s
END SUB
