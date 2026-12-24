DEFINT A-Z
DECLARE SUB D (x1, y1, x2, y2)
ON ERROR GOTO H
SCREEN 13
LINE (0, 0)-(30, 7), 1: LINE (30, 8)-(0, 1), 2: LINE (0, 10)-(7, 35), 3: LINE (20, 35)-(12, 10), 4
LINE (40, 0)-(60, 20), 5: LINE (60, 0)-(40, 20), 6: LINE (30, 35)-(45, 12), 7: LINE (62, 3)-(62, 3), 8
D 0, 0, 65, 36
CLS : LINE (0, 0)-(40, 9), 1, , &HF0CC: LINE (40, 12)-(0, 21), 2, , &HF0CC: LINE (50, 0)-(50, 25), 3, , &HAAF1: LINE (54, 25)-(54, 0), 3, , &HAAF1
LINE (2, 24)-(30, 34), 4, B, &HF018: LINE (30, 24)-(48, 34), 5, BF, &HF018
D 0, 0, 60, 36
CLS : LINE (-10, -5)-(30, 17), 1: LINE (-1000, 20)-(1000, 25), 2: LINE (300, 30)-(400, 38), 3: LINE (10, 190)-(20, 230), 4: LINE (-32768, 30)-(32767, 31), 5: LINE (-20, -20)-(-5, -3), 6
D 0, 0, 40, 36
D 280, 25, 319, 40
D 0, 185, 30, 199
CLS : LINE (5, 5)-(-20, 12), 1, B: LINE (-5, 15)-(10, 20), 2, BF: LINE (315, 0)-(330, 10), 3, BF, 0: LINE (20, 3)-(10, 9), 4, BF: LINE (30, 9)-(25, 3), 5, B
D 0, 0, 40, 22
D 310, 0, 319, 12
z = 300: CLS : LINE -(5, 5): LINE STEP(3, 3)-STEP(5, -2), 2: LINE (1, 20)-STEP(6, 0), 3: PSET STEP(2, 2), 4: PSET (30, 5): LINE STEP(1, 1)-(40, 3), z
D 0, 0, 42, 24
LINE (0, 0)-(5, 5), -1: PRINT POINT(3, 3): z = 256: LINE (0, 0)-(5, 5), z: PRINT POINT(3, 3): z = 257: PSET (1, 1), z: PRINT POINT(1, 1): PSET (1, 1), -5: PRINT POINT(1, 1)
END
H: PRINT "err"; ERR: RESUME NEXT
SUB D (x1, y1, x2, y2)
FOR y = y1 TO y2: a$ = "": FOR x = x1 TO x2: c = POINT(x, y): IF c = 0 THEN a$ = a$ + "." ELSE IF c < 0 THEN a$ = a$ + "?" ELSE a$ = a$ + MID$("123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ", ((c - 1) AND 31) + 1, 1)
NEXT: PRINT RTRIM$(a$): NEXT: PRINT "--"; POINT(0); POINT(1)
END SUB
