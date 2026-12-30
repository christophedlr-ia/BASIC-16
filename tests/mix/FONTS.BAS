' QBX's font library (FONTBENR): the pixels drawn
DEFINT A-Z
'$INCLUDE: 'FONTB.BI'
DECLARE SUB SumScr (w, h)
DIM fi AS FontInfo
OPEN "RES" FOR OUTPUT AS #9
SCREEN 9
n = RegisterFonts("TMSRE.FON")
l = LoadFont("n1/n2/n3")
PRINT #9, n; l; FontErr
FOR i = 1 TO 3
  SelectFont i
  GetFontInfo fi
  w = OutGText(10, 60! * i, "Hello, Font" + STR$(i))
  PRINT #9, w; fi.PixHeight; fi.AvgWidth; GetGTextLen("Hello"); FontErr
NEXT
SumScr 640, 350
END

SUB SumScr (w, h)
  VIEW: WINDOW
  s& = 0
  FOR y = 0 TO h - 1 STEP 3: FOR x = y MOD 5 TO w - 1 STEP 5
    p = POINT(x, y): IF p THEN s& = (s& * 3 + p * 7& + x + y) MOD 1000003
  NEXT: NEXT
  PRINT #9, "sum"; s&
END SUB
