' Strings of bytes: MKI$...MKC$, CVI...CVC, the MBF forms; MID$ statement,
' LSET/RSET, FIELD with a random file
TYPE Pair
    a AS INTEGER
    b AS STRING * 3
END TYPE
TYPE Other
    x AS LONG
    y AS STRING * 6
END TYPE
DIM f AS STRING * 6, p AS Pair, o AS Other, w(2) AS STRING
DIM i AS INTEGER, l AS LONG, s AS SINGLE, d AS DOUBLE, c AS CURRENCY
i = -2: l = 70000: s = 1.5: d = -2.25#: c = 12.3456@
a$ = MKI$(i) + MKL$(l) + MKS$(s) + MKD$(d) + MKC$(c)
PRINT LEN(a$);
FOR k = 1 TO LEN(a$): PRINT HEX$(ASC(MID$(a$, k, 1))); " ";: NEXT: PRINT
PRINT CVI(a$); CVL(MID$(a$, 3)); CVS(MID$(a$, 7)); CVD(MID$(a$, 11)); CVC(MID$(a$, 19))
m$ = MKSMBF$(s) + MKDMBF$(d)
FOR k = 1 TO LEN(m$): PRINT HEX$(ASC(MID$(m$, k, 1))); " ";: NEXT: PRINT
PRINT CVSMBF(m$); CVDMBF(MID$(m$, 5)); CVD(MKD$(3.5)) * 2; CVS(MKS$(i)) + 1
x& = CVL(MKL$(-5)) + CVI(MKI$(7))
PRINT x&; CVC(MKC$(c)) * 2

' MID$ statement
a$ = "abcdef"
MID$(a$, 2) = "XY"
PRINT a$
MID$(a$, 3, 1) = "ZZZ"
PRINT a$
MID$(a$, 5) = "123456"
PRINT a$; LEN(a$)
f = "fixed!"
MID$(f, 2, 2) = a$
w(1) = "element"
MID$(w(1), 1, 3) = "ELE"
PRINT f; " "; w(1)

' LSET / RSET
b$ = "1234567"
LSET b$ = "ab"
PRINT "["; b$; "]"
RSET b$ = "cd"
PRINT "["; b$; "]"
RSET b$ = "too long a value"
PRINT "["; b$; "]"
LSET f = "L"
PRINT "["; f; "]"
RSET p.b = "R"
p.a = 9
PRINT "["; p.b; "]"
o.x = &H41424344
LSET p = o
PRINT p.a; "["; p.b; "]"

' FIELD
OPEN "FLD.DAT" FOR RANDOM AS #1 LEN = 12
FIELD #1, 4 AS nm$, 2 AS n$, 6 AS rest$
FOR r = 1 TO 3
    LSET nm$ = "N" + LTRIM$(STR$(r))
    LSET n$ = MKI$(r * 100)
    RSET rest$ = STRING$(r, "*")
    PUT #1, r
NEXT
FOR r = 3 TO 1 STEP -1
    GET #1, r
    PRINT "["; nm$; "]"; CVI(n$); "["; rest$; "]"
NEXT
FIELD 1, 2 AS x$
GET #1, 2
PRINT "["; x$; "]"; LOF(1)
CLOSE #1
KILL "FLD.DAT"
