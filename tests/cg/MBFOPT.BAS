' /MBF: CVS, CVD, MKS$ and MKD$ use the Microsoft Binary Format
DEFINT A-Z
DECLARE SUB H (a$)
s! = 1.5: d# = -2.25
H MKS$(s!): H MKD$(d#): H MKSMBF$(s!): H MKDMBF$(d#)
PRINT CVS(MKS$(s!)); CVD(MKD$(d#)); CVSMBF(MKS$(s!)); CVDMBF(MKD$(d#))
PRINT CVS(CHR$(0) + CHR$(0) + CHR$(32) + CHR$(132)); CVD(STRING$(6, 0) + CHR$(32) + CHR$(132))
H MKI$(5): H MKL$(70000): H MKC$(1.25@): PRINT CVC(MKC$(1.25@))
OPEN "MBF.DAT" FOR RANDOM AS #1 LEN = 12
FIELD #1, 4 AS a$, 8 AS b$
LSET a$ = MKS$(3.25): LSET b$ = MKD$(100.5#): PUT #1, 1
CLOSE #1
OPEN "MBF.DAT" FOR BINARY AS #1: x$ = SPACE$(12): GET #1, 1, x$: H x$: CLOSE : KILL "MBF.DAT"
SUB H (a$)
  FOR i = 1 TO LEN(a$): PRINT RIGHT$("0" + HEX$(ASC(MID$(a$, i, 1))), 2); " "; : NEXT
  PRINT
END SUB
