' QBX's chart library (CHRTBENR): the pixels drawn
DEFINT A-Z
'$INCLUDE: 'FONTB.BI'
'$INCLUDE: 'CHRTB.BI'
DECLARE SUB SumScr (w, h)
DIM env AS ChartEnvironment, c(1 TO 4) AS STRING, v(1 TO 4) AS SINGLE, e(1 TO 4)
OPEN "RES" FOR OUTPUT AS #9
FOR i = 1 TO 4: c(i) = "Q" + LTRIM$(STR$(i)): v(i) = i * i + 1.5: NEXT
ChartScreen 9
FOR k = 1 TO 3
 DefaultChart env, k, 1
 env.MainTitle.Title = "Title": env.XAxis.AxisTitle.Title = "X": env.YAxis.AxisTitle.Title = "Y"
 Chart env, c(), v(), 4
 PRINT #9, k; ChartErr
 SumScr 640, 350
 CLS
NEXT
DefaultChart env, 5, 1
ChartPie env, c(), v(), e(), 4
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
