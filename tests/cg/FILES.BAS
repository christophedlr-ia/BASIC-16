' File I/O: OPEN (both forms), PRINT #, WRITE #, INPUT #, LINE INPUT #,
' GET/PUT, SEEK, EOF/LOF/LOC, FREEFILE, FILEATTR, INPUT$, KILL, NAME,
' directories
TYPE Rec
    id AS INTEGER
    big AS LONG
    v AS DOUBLE
END TYPE
DIM r AS Rec, q AS Rec, a(3) AS INTEGER
DIM i AS INTEGER, n AS INTEGER, l AS LONG, d AS DOUBLE, c AS CURRENCY

' sequential files
OPEN "T1.TXT" FOR OUTPUT AS #1
PRINT #1, "first line"; 12; -3.5
PRINT #1, "a", "b";
PRINT #1, TAB(20); "c"; SPC(2)
PRINT #1, "|"
WRITE #1, "w", 5, 2.5, -7
PRINT #1, 1234567, 0.125#; 99.5@
PRINT #1,
CLOSE #1
OPEN "T1.TXT" FOR APPEND AS 1
PRINT #1, "appended"
CLOSE 1

OPEN "T1.TXT" FOR INPUT AS #2
LINE INPUT #2, s$
PRINT "["; s$; "]"
LINE INPUT #2, s$
PRINT "["; s$; "]"
INPUT #2, s$, i, x!, n
PRINT s$; i; x!; n
INPUT #2, l, d, c
PRINT l; d; c
PRINT LOC(2); LOF(2); SEEK(2); EOF(2)
DO UNTIL EOF(2)
    LINE INPUT #2, s$
    PRINT "<"; s$; ">"
LOOP
PRINT EOF(2)
CLOSE

' the old form, FREEFILE, FILEATTR, INPUT$
f = FREEFILE
PRINT "free"; f
OPEN "I", f, "T1.TXT"
PRINT FILEATTR(f, 1)
PRINT INPUT$(5, #f); "|"; INPUT$(3, f)
CLOSE f

' random access records
OPEN "T2.DAT" FOR RANDOM AS #3 LEN = LEN(r)
FOR i = 1 TO 4
    r.id = i: r.big = i * 100000: r.v = i / 4
    PUT #3, i, r
NEXT
r.id = 99
PUT #3, , r
PRINT LOF(3); LOC(3); FILEATTR(3, 1)
FOR i = 5 TO 1 STEP -2
    GET #3, i, q
    PRINT q.id; q.big; q.v;
NEXT
PRINT
SEEK #3, 2
GET #3, , q
PRINT q.id; SEEK(3)
CLOSE #3

' binary files
OPEN "T3.BIN" FOR BINARY AS #4
s$ = "HELLO"
PUT #4, , s$
a(1) = 258: a(2) = -1
PUT #4, , a(1)
PUT #4, , a(2)
l = 305419896
PUT #4, 12, l
PRINT LOF(4); LOC(4)
t$ = SPACE$(3)
GET #4, 2, t$
PRINT t$; SEEK(4)
GET #4, 6, n
PRINT n
GET #4, , n
PRINT n
GET #4, 12, l
PRINT l; HEX$(l)
SEEK 4, 1
PRINT INPUT$(5, 4)
CLOSE #4

' several files at once, CLOSE list, RESET
OPEN "T4.TXT" FOR OUTPUT AS #5
OPEN "T5.TXT" FOR OUTPUT AS #6
OPEN "O", #7, "T6.TXT"
PRINT #5, "five": PRINT #6, "six": WRITE #7, "seven", 7
CLOSE #5, 6
RESET
OPEN "T6.TXT" FOR INPUT AS #1
LINE INPUT #1, s$
PRINT s$
CLOSE

' files and directories
NAME "T4.TXT" AS "T7.TXT"
PRINT DIR$("T7.TXT"); "/"; DIR$("T4.TXT"); "/"
KILL "T7.TXT"
PRINT DIR$("T7.TXT"); "/"
MKDIR "SUBD"
CHDIR "SUBD"
OPEN "X.TXT" FOR OUTPUT AS #1: CLOSE #1
PRINT DIR$("*.TXT")
CHDIR ".."
KILL "SUBD\X.TXT"
RMDIR "SUBD"
KILL "T*.*"
PRINT DIR$("T*.*"); "/"

' WRITE to the screen; TAB/SPC end a PRINT like ';'
WRITE 1, "two", 3.5
WRITE
PRINT "x"; TAB(5)
PRINT "y"; SPC(2)
PRINT "z"
