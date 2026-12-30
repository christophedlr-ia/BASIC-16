' TRY around SUBs of a module compiled by BC (VBTRYM.QBM); ERL
DECLARE SUB Bcsub (n AS INTEGER, s AS STRING)
DECLARE SUB Back (n AS INTEGER)
DIM i AS INTEGER, k AS INTEGER, m AS LONG, t AS STRING
10 TRY
20   Bcsub 1, "one"
30   Bcsub 2, "two"
CATCH
  PRINT "bc"; ERR; ERL
END TRY
40 TRY
  Bcsub 3, "three"
CATCH
  PRINT "through bc"; ERR; ERL
END TRY
FOR k = 1 TO 2
  IF k = 2 THEN m = FRE("")
  FOR i = 1 TO 100
    TRY
      Bcsub 2, "again"
    CATCH
      t = t + "x"
    END TRY
  NEXT i
NEXT k
PRINT LEN(t); ABS(m - FRE("")) < 120
END

SUB Back (n AS INTEGER)
50 TRY
    IF n = 3 THEN ERROR 74
  FINALLY
    PRINT "back"; ERR; ERL
  END TRY
END SUB
