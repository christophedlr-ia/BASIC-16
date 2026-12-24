ON ERROR GOTO H: CLS : CLS : OPEN "RES" FOR OUTPUT AS #9: w = 80: h = 25
n = 1: COLOR 14, 1: PRINT "hello"; : c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 2: COLOR 30, 3: CLS : PRINT "x"; : PRINT #9, HEX$(SCREEN(1, 1, 1)); SCREEN(1, 1); HEX$(SCREEN(2, 2, 1)): c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 3: COLOR 7, 0: CLS : LOCATE 3, 5, 1, 2, 4: DEF SEG = &H40: PRINT #9, HEX$(PEEK(&H60)); HEX$(PEEK(&H61)): LOCATE , , 0: PRINT #9, HEX$(PEEK(&H60)); HEX$(PEEK(&H61)): c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 4: WIDTH 40: w = 40: PRINT "forty", "b", "c": PRINT STRING$(45, "x"): c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 5: WIDTH 80, 43: w = 80: h = 43: LOCATE 43, 1: PRINT "last"; : LOCATE 42: PRINT "z": DEF SEG = &H40: PRINT #9, PEEK(&H84); PEEK(&H49): c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 6: WIDTH 80, 50: h = 50: LOCATE 50, 1: PRINT "last"; : c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 7: WIDTH 80, 25: h = 25: KEY ON: PRINT "k": c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 8: FOR i = 1 TO 30: PRINT i: NEXT: LOCATE 25, 1: PRINT "zz"; : c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 9: KEY 1, "abcdefghij" + CHR$(13): KEY OFF: c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 10: PRINT "page0": n = 10: c = CSRLIN: p = POS(0): GOSUB D: CLS
n = 11: OPEN "SCRN:" FOR OUTPUT AS #2: PRINT #2, "scrn"; : PRINT "x"; : PRINT #2, "y": CLOSE #2: c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
n = 13: PRINT "a", "b", "c", "d", "e", "f": PRINT "x"; TAB(79); "yz1": c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS

n = 15: SHELL "ECHO hi": PRINT "after shell": c = CSRLIN: p = POS(0): PRINT #9, "--"; n: GOSUB D: CLS
END
D: DEF SEG = &HB800: a$ = "": FOR y = 0 TO h - 1: l$ = "": FOR x = 0 TO w - 1: l$ = l$ + CHR$(PEEK((y * w + x) * 2)): NEXT: IF LTRIM$(RTRIM$(l$)) <> "" THEN PRINT #9, y + 1; "|"; RTRIM$(l$); "|"; HEX$(PEEK(y * w * 2 + 1))
NEXT: PRINT #9, "at"; c; p: RETURN
H: PRINT #9, "err"; ERR; n: RESUME NEXT
