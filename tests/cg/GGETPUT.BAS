DEFINT A-Z
DECLARE SUB D (x1, y1, x2, y2)
ON ERROR GOTO H
PRINT "1:"; : DIM a(100): SCREEN 13: LINE (0, 0)-(9, 3), 200: PSET (3, 0), 7: GET (0, 0)-(9, 3), a: PRINT a(0); a(1); a(2); a(3); a(4); a(5); a(6)
PRINT "2:"; : PUT (20, 5), a: D 0, 0, 32, 9: PUT (20, 5), a: PRINT POINT(20, 5); POINT(0); POINT(1)
PRINT "3:"; : LINE (20, 5)-(32, 9), 15, BF: PUT (20, 5), a, AND: PRINT POINT(20, 5); POINT(21, 5): PUT (20, 5), a, PRESET: PRINT POINT(20, 5); POINT(21, 5); POINT(23, 5): PUT (20, 5), a, OR: PRINT POINT(20, 5)
PRINT "4:"; : PUT (311, 5), a
PRINT "5:"; : PUT (310, 5), a: PRINT POINT(0); POINT(1)
PRINT "6:"; : PUT (310, 197), a
PRINT "7:"; : PUT (-1, 5), a
PRINT "8:"; : GET (0, 0)-(320, 3), a
PRINT "9:"; : GET (0, 0)-(319, 3), a
PRINT "10:"; : GET (9, 3)-(0, 0), a(10): PRINT a(10); a(11); a(12)
PRINT "11:"; : GET (0, 0)-STEP(5, 1), a(90): PRINT a(90); a(91): PRINT POINT(0); POINT(1)
PRINT "12:"; : GET (0, 0)-(8, 1), a(91)
PRINT "13:"; : GET (0, 0)-(8, 1), a(92)
PRINT "14:"; : a(0) = 0: a(1) = 5: PUT (0, 0), a
PRINT "15:"; : a(0) = 80: a(1) = 0: PUT (0, 0), a
PRINT "16:"; : a(0) = 77: a(1) = 1: PUT (100, 100), a, PSET: PRINT POINT(108, 100); POINT(109, 100)
PRINT "17:"; : a(0) = 8000: a(1) = 10: PUT (0, 0), a
PRINT "18:"; : VIEW (10, 10)-(100, 100): GET (0, 0)-(3, 3), a: PUT (88, 5), a
PRINT "19:"; : PUT (87, 5), a: PUT (0, 0), a, PSET
PRINT "20:"; : VIEW: WINDOW (0, 0)-(319, 199): GET (0, 0)-(3, 3), a: PUT (0, 0), a, PSET
PRINT "21:"; : PUT (0, 10), a, PSET: WINDOW: PSET (0, 199), 9: GET (0, 198)-(1, 199), a: PRINT a(2); a(3)
PRINT "22:"; : SCREEN 1: LINE (0, 0)-(9, 3), 2: PSET (3, 0), 3: GET (0, 0)-(9, 3), a: PRINT a(0); a(1); a(2); a(3); a(4); a(5); a(6); a(7): PUT (21, 5), a: D 0, 0, 35, 9
PRINT "23:"; : PUT (22, 5), a, PRESET: D 16, 4, 36, 9: PUT (311, 0), a
PRINT "24:"; : SCREEN 2: LINE (0, 0)-(12, 3): PSET (3, 0), 0: GET (1, 0)-(12, 3), a: PRINT a(0); a(1); a(2); a(3); a(4); a(5); a(6); a(7): PUT (21, 5), a: D 0, 0, 35, 9
PRINT "25:"; : SCREEN 9: LINE (0, 0)-(12, 3), 5: PSET (3, 0), 10: GET (1, 0)-(12, 3), a: PRINT a(0); a(1); a(2); a(3); a(4); a(5); a(6); a(7); a(8); a(9); a(17); a(18): PUT (21, 5), a: D 0, 0, 35, 9
PRINT "26:"; : PUT (21, 5), a, PRESET: D 16, 4, 36, 9
PRINT "27:"; : SCREEN 12: LINE (0, 0)-(12, 3), 5: PSET (3, 0), 10: GET (1, 0)-(12, 3), a: PRINT a(0); a(1); a(2); a(3); a(4); a(5); a(6): PUT (21, 5), a, PSET: PRINT POINT(23, 5); POINT(24, 5); POINT(21, 5)
PRINT "28:"; : SCREEN 11: LINE (0, 0)-(12, 3): GET (1, 0)-(12, 3), a: PRINT a(0); a(1); a(2); a(3); a(4)
END
H: PRINT "err"; ERR: RESUME NEXT
SUB D (x1, y1, x2, y2)
FOR y = y1 TO y2: a$ = "": FOR x = x1 TO x2: c = POINT(x, y): IF c = 0 THEN a$ = a$ + "." ELSE IF c < 0 THEN a$ = a$ + "?" ELSE a$ = a$ + MID$("123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ", ((c - 1) AND 31) + 1, 1)
NEXT: PRINT RTRIM$(a$): NEXT: PRINT "--"; POINT(0); POINT(1)
END SUB
