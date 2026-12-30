DEFINT A-Z
DECLARE SUB Show (text$, n AS INTEGER)
' the colors of each kind of word
TYPE Point
    x AS SINGLE
    y AS SINGLE
END TYPE
CONST Max = &H7F, Rate# = 1.5E-3
DIM p(1 TO 10) AS Point, name$
DATA red, it's, "a:b", 12: REM a remark
FOR i = 1 TO Max STEP 2
    IF i MOD 10 = 0 THEN PRINT "i ="; i ELSE Show "‚", i
NEXT i
TRY
    THROW 5
CATCH
	PRINT ERR, 'after a tab
FINALLY
END TRY
END

SUB Show (text$, n AS INTEGER)
    PRINT text$; n
END SUB
