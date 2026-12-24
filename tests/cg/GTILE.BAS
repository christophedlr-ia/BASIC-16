DEFINT A-Z
DECLARE SUB D (x1, y1, x2, y2)
ON ERROR GOTO H
PRINT "1:"; : SCREEN 13: LINE (0, 0)-(40, 20), 1, B: LINE (0, 10)-(40, 10), 2: PAINT (3, 3), 2, 1: D 0, 0, 44, 22
PRINT "2:"; : CLS : LINE (0, 0)-(40, 20), 1, B: LINE (0, 10)-(30, 10), 2: PAINT (3, 3), 2, 1: D 0, 0, 44, 22
PRINT "3:"; : CLS : LINE (0, 0)-(40, 20), 1, B: LINE (10, 5)-(20, 12), 2, BF: LINE (13, 7)-(17, 9), 3, BF: PAINT (3, 3), 2, 1: D 0, 0, 44, 22
PRINT "4:"; : CLS : LINE (0, 0)-(40, 20), 1, B: LINE (1, 10)-(39, 10), 2: PAINT (3, 10), 2, 1: D 0, 0, 44, 22
PRINT "5:"; : CLS : LINE (0, 0)-(40, 20), 1, B: LINE (1, 8)-(39, 10), 2, BF: PAINT (3, 3), CHR$(2), 1: D 0, 0, 44, 22
PRINT "6:"; : CLS : LINE (0, 0)-(40, 20), 1, B: LINE (1, 8)-(39, 10), 2, BF: PAINT (3, 3), CHR$(2), 1, CHR$(2): D 0, 0, 44, 22
PRINT "7:"; : CLS : LINE (0, 0)-(40, 20), 1, B: LINE (1, 8)-(39, 10), 2, BF: PAINT (3, 3), CHR$(2), 1, CHR$(2) + CHR$(2)
PRINT "8:"; : PAINT (3, 3), 2, 2
PRINT "9:"; : LINE (0, 0)-(40, 20), 15, B: PAINT (3, 3): PRINT POINT(3, 3)
PRINT "10:"; : CLS : LINE (0, 0)-(40, 20), 7, B: PAINT (3, 3), , 7: PRINT POINT(3, 3): PAINT (3, 3), 3: PRINT POINT(3, 3); POINT(100, 100)
PRINT "11:"; : CLS : VIEW (5, 5)-(20, 12): PAINT (3, 3), 4: VIEW: D 0, 0, 25, 15: PRINT POINT(0); POINT(1)
PRINT "12:"; : CLS : WINDOW (0, 0)-(319, 199): LINE (0, 0)-(20, 10), 1, B: PAINT (3, 3), 4, 1: PRINT POINT(0); POINT(1): WINDOW: D 0, 187, 23, 199
PRINT "13:"; : CLS : FOR i = 0 TO 40: PSET (i, 10 + (i AND 1) * 3), 1: PSET (i, 12), 1: NEXT: LINE (0, 0)-(40, 20), 1, B: PAINT (3, 3), 4, 1: D 0, 0, 44, 22
PRINT "14:"; : CLS : CIRCLE (20, 20), 15, 1: LINE (20, 0)-(20, 30), 1: PAINT (15, 20), 4, 1: D 0, 0, 40, 40
END
H: PRINT "err"; ERR: RESUME NEXT
SUB D (x1, y1, x2, y2)
FOR y = y1 TO y2: a$ = "": FOR x = x1 TO x2: c = POINT(x, y): IF c = 0 THEN a$ = a$ + "." ELSE IF c < 0 THEN a$ = a$ + "?" ELSE a$ = a$ + MID$("123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ", ((c - 1) AND 31) + 1, 1)
NEXT: PRINT RTRIM$(a$): NEXT: PRINT "--"; POINT(0); POINT(1)
END SUB
