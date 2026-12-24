DEFINT A-Z
DECLARE SUB D (x1, y1, x2, y2)
ON ERROR GOTO H
SCREEN 13
LINE (0, 0)-(40, 20), 1, B: LINE (10, 5)-(30, 15), 1, B: LINE (20, 0)-(20, 5), 1: PAINT (3, 3), 2, 1: D 0, 0, 44, 22
CLS : LINE (5, 5)-(15, 15), 3, BF: PAINT (8, 8), 4: D 0, 0, 20, 18: PAINT (8, 8), 4, 9: PRINT POINT(0, 0); POINT(300, 190)
CLS : LINE (0, 0)-(30, 20), 1, B: PAINT (3, 3), CHR$(1) + CHR$(2) + CHR$(3), 1: D 0, 0, 32, 22
CLS : LINE (0, 0)-(30, 20), 1, B: PAINT (3, 3), "", 1
PAINT (3, 3), STRING$(65, 1), 1
PAINT (400, 3), 2, 1: PAINT (0, 0), 5, 1: D 0, 0, 5, 5
PAINT (3, 3), 5, 1: D 0, 0, 32, 4
SCREEN 9: LINE (0, 0)-(40, 20), 1, B: PAINT (3, 3), CHR$(170) + CHR$(0) + CHR$(255) + CHR$(0) + CHR$(85) + CHR$(255) + CHR$(0) + CHR$(0), 1: D 0, 0, 44, 22
PAINT (3, 3), CHR$(0) + CHR$(15) + CHR$(0) + CHR$(1), 1: D 0, 0, 44, 22
PAINT (3, 3), 3, 1: PAINT (3, 3), CHR$(255) + CHR$(0) + CHR$(0) + CHR$(0) + CHR$(0) + CHR$(255), 1, CHR$(255) + CHR$(255) + CHR$(0) + CHR$(0): D 0, 0, 44, 22
PAINT (3, 3), CHR$(255) + CHR$(255) + CHR$(0) + CHR$(0), 1: D 0, 0, 44, 5
SCREEN 1: LINE (0, 0)-(40, 20), 1, B: PAINT (3, 3), CHR$(&HE4) + CHR$(&H1B), 1: D 0, 0, 44, 22
SCREEN 2: LINE (0, 0)-(40, 20), 1, B: PAINT (3, 3), CHR$(&HF1) + CHR$(&HAA), 1: D 0, 0, 44, 22
SCREEN 12: LINE (0, 0)-(40, 20), 14, B: PAINT (3, 3), CHR$(&HF0) + CHR$(&HAA), 14: D 0, 0, 44, 22
END
H: PRINT "err"; ERR: RESUME NEXT
SUB D (x1, y1, x2, y2)
FOR y = y1 TO y2: a$ = "": FOR x = x1 TO x2: c = POINT(x, y): IF c = 0 THEN a$ = a$ + "." ELSE IF c < 0 THEN a$ = a$ + "?" ELSE a$ = a$ + MID$("123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ", ((c - 1) AND 31) + 1, 1)
NEXT: PRINT RTRIM$(a$): NEXT: PRINT "--"; POINT(0); POINT(1)
END SUB
