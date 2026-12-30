' Addresses and ports of any type; with /D, the overflows BC checks
ON ERROR GOTO h
DIM l AS LONG, s AS SINGLE, d AS DOUBLE
DEF SEG = &HB800
l = 40000: s = 40001: d = 40002
10 POKE l, 65: POKE s, 66: POKE d, 67
20 PRINT PEEK(l); PEEK(s); PEEK(d); PEEK(40000); PEEK(-25536); PEEK(40001!)
l = -25536: s = -25535
30 PRINT PEEK(l); PEEK(s)
l = 47104: DEF SEG = l: PRINT PEEK(40000)
s = 47104: DEF SEG = s: PRINT PEEK(40000)
l = 70000
40 k% = -1: k% = PEEK(l): PRINT k%
50 DEF SEG = l
60 k% = l: PRINT k%
l = 97: k% = INP(l) AND 0: PRINT k%
s = 97: k% = INP(s) AND 0: PRINT k%
70 PRINT CHR$(l); LEFT$("abc", l); MID$("abcdef", l - 95, 1)
END
h: PRINT "err"; ERR; ERL: RESUME NEXT
