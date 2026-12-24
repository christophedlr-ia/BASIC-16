DEFINT A-Z
DECLARE SUB D (x1, y1, x2, y2)
ON ERROR GOTO H
SCREEN 13
CIRCLE (20, 20), 10, 1: CIRCLE (45, 20), 0, 2: CIRCLE (50, 20), 1, 3: CIRCLE (60, 20), 2, 4: CIRCLE (70, 20), 3, 5: CIRCLE (20, 20), 17, 6
D 0, 0, 76, 40
CLS : CIRCLE (20, 20), 15, 1, , , 1: CIRCLE (50, 20), 15, 2, , , .3: CIRCLE (75, 20), 15, 3, , , 3
D 0, 0, 92, 40
CLS : CIRCLE (20, 20), 15, 1, 0, 1.5: CIRCLE (50, 20), 15, 2, -1, -2.5: CIRCLE (85, 20), 15, 3, 3, 1: CIRCLE (20, 20), 9, 4, -.001, 6.2
D 0, 0, 102, 40
CLS : CIRCLE (20, 20), 12, 5, 4, 5: CIRCLE (50, 20), 15, 2, -4, 5.5, 1: CIRCLE (85, 20), 15, 3, 1, 1: CIRCLE (5, 5), 9, 4: CIRCLE (20, 20), 9, 4, -3.14159, -3.14159
D 0, 0, 102, 40
CIRCLE (20, 20), 5, 1, 7, 1
CIRCLE (20, 20), 5, 1, 1, 6.3
CIRCLE (20, 20), 5, 1, -6.2832, 1
CIRCLE (20, 20), -5, 1: CLS
CIRCLE (20, 20), 5, 1, , , -1
CIRCLE (20, 20), 5.6, 1, , , 0: CIRCLE (40, 20), 5.4, 2: CIRCLE (60, 20), 5.5, 3
D 0, 10, 70, 30
CLS : LINE (3, 3)-(4, 4): CIRCLE STEP(10, 10), 4, 5: D 0, 0, 30, 20
END
H: PRINT "err"; ERR: RESUME NEXT
SUB D (x1, y1, x2, y2)
FOR y = y1 TO y2: a$ = "": FOR x = x1 TO x2: c = POINT(x, y): IF c = 0 THEN a$ = a$ + "." ELSE IF c < 0 THEN a$ = a$ + "?" ELSE a$ = a$ + MID$("123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ", ((c - 1) AND 31) + 1, 1)
NEXT: PRINT RTRIM$(a$): NEXT: PRINT "--"; POINT(0); POINT(1)
END SUB
