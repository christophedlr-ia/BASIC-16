ON ERROR GOTO H: CLS : CLS : OPEN "RES" FOR OUTPUT AS #9: w = 80: h = 25
n = 0: c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 1: FOR i = 1 TO 30: PRINT i: NEXT: c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 2: PRINT STRING$(80, "a"): PRINT "b": c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 3: PRINT STRING$(80, "a"); : c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 4: PRINT STRING$(80, "a"); "b": PRINT STRING$(200, "c"); : c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 5: LOCATE 25, 78: PRINT "xyz"; : c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 6: LOCATE 25, 78: PRINT "wxyzt": c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 7: PRINT "a"; CHR$(9); "b"; CHR$(10); "c"; CHR$(28); "d"; CHR$(29); CHR$(29); "e"; CHR$(31); "f"; CHR$(30); CHR$(30); "g"; CHR$(7); CHR$(8); "h"; CHR$(27); CHR$(0); CHR$(127); CHR$(255): c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 8: PRINT "abc"; CHR$(11); "d"; : c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 9: PRINT "abc"; CHR$(12); "d"; : c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 10: PRINT "abc"; CHR$(13); "d"; CHR$(10); "e": c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 11: VIEW PRINT 5 TO 8: FOR i = 1 TO 6: PRINT i: NEXT: LOCATE 6, 3: PRINT "x"; : LOCATE 1, 1: LOCATE 9, 1: c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 12: VIEW PRINT 10 TO 5: VIEW PRINT 0 TO 5: VIEW PRINT 1 TO 26: PRINT "q": c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 13: VIEW PRINT: PRINT "z": c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
END
D: DEF SEG = &HB800: a$ = "": FOR y = 0 TO h - 1: l$ = "": FOR x = 0 TO w - 1: l$ = l$ + CHR$(PEEK((y * w + x) * 2)): NEXT: IF LTRIM$(RTRIM$(l$)) <> "" THEN PRINT #9, y + 1; "|"; RTRIM$(l$); "|"; HEX$(PEEK(y * w * 2 + 1))
NEXT: PRINT #9, "at"; c; p: RETURN
H: PRINT #9, "err"; ERR; n: RESUME NEXT
