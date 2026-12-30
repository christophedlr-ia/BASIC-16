' TRY: recursion, plain GOSUB, DEF FN in a TRY, many TRYs
DEFINT A-Z
DECLARE FUNCTION R (n)
PRINT R(3)
GOSUB a
PRINT "end"
FOR i = 1 TO 2000
  TRY
    IF i MOD 2 THEN ERROR 5
    k = k + 1
  CATCH
    k = k + 2
  FINALLY
    k = k + 1
  END TRY
NEXT i
PRINT k
END
a: GOSUB b
PRINT "a"
RETURN
b:
TRY
  FOR j = 1 TO 3
    SELECT CASE j
    CASE 2: ERROR 77
    END SELECT
  NEXT j
CATCH
  PRINT "b"; j; ERR
END TRY
RETURN
FUNCTION R (n)
  DIM q AS STRING
  q = q + CHR$(48 + n)
  TRY
    IF n = 0 THEN ERROR 12
    R = R(n - 1)
  CATCH WHEN n = 2
    PRINT q; ERR;
    R = 8
  FINALLY
    PRINT "f"; n;
  END TRY
END FUNCTION
