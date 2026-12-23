' PRINT USING (screen and file): every item type, separators, formats
DIM i AS INTEGER, l AS LONG, s AS SINGLE, d AS DOUBLE, c AS CURRENCY
DIM f AS STRING * 4
i = -12: l = 123456: s = 3.14159: d = -2.5D+100: c = 1234.5678@: f = "fix"
PRINT USING "##.## "; 3.14159; i; s
PRINT USING "#####,.##"; l; c
PRINT USING "+#.##^^^^ "; d; s
PRINT USING "**$###.## "; 5.5, -3
PRINT USING "& and \  \ !"; "first"; "second"; "third"
PRINT USING "[&]"; f;
PRINT USING "<&>"; "x"
fmt$ = "Item ## costs $$##.##"
FOR k = 1 TO 3
    PRINT USING fmt$; k; k * 1.25
NEXT
PRINT USING "###"; 12345
PRINT USING "_#_&#"; 7
OPEN "US.TXT" FOR OUTPUT AS #1
PRINT #1, USING "##.#|"; 1.25; 2.75;
PRINT #1, USING "&"; "end"
CLOSE #1
OPEN "US.TXT" FOR INPUT AS #1
LINE INPUT #1, a$
PRINT a$
CLOSE #1
KILL "US.TXT"
