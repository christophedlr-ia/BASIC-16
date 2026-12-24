' BSAVE etc, LSET, CVx errors
ON ERROR GOTO H
DIM a(9) AS INTEGER: FOR i = 0 TO 9: a(i) = i * 257: NEXT
DEF SEG = VARSEG(a(0)): BSAVE "B", VARPTR(a(0)), 20: DEF SEG
OPEN "B" FOR BINARY AS #1: PRINT LOF(1): s$ = SPACE$(LOF(1)): GET #1, , s$: PRINT CVI(MID$(s$, 2)) = VARSEG(a(0)); CVI(MID$(s$, 4)) = VARPTR(a(0)): FOR i = 6 TO LEN(s$): PRINT HEX$(ASC(MID$(s$, i))); " "; : NEXT: PRINT ASC(s$): CLOSE
ERASE a: BLOAD "B": PRINT a(3): ERASE a: DEF SEG = VARSEG(a(0)): BLOAD "B", VARPTR(a(2)): PRINT a(3); a(5)
BLOAD "NOPE": OPEN "C" FOR OUTPUT AS #1: PRINT #1, "xx": CLOSE : BLOAD "C"
PRINT CVI("a"): PRINT CVL("abc"): PRINT CVD("1234567"): PRINT CVI("ab" + "c")
PRINT CVSMBF(MKS$(1E+38)): PRINT CVDMBF("abcdefgh")
PRINT ASC(MID$(MKSMBF$(1E+38), 4)): PRINT ASC(MID$(MKSMBF$(3E+38), 4)): PRINT CVSMBF(MKSMBF$(0)); CVSMBF(MKSMBF$(1E-38)); CVSMBF(MKSMBF$(1E-42))
m$ = MKDMBF$(1D+300): PRINT CVDMBF(MKDMBF$(-1.1#)); CVDMBF(MKDMBF$(1D-300)): x# = 1.23456789012345#: PRINT CVDMBF(MKDMBF$(x#)) - x#
a$ = "abc": MID$(a$, 0) = "x": MID$(a$, 4) = "x": MID$(a$, 1, -1) = "x": MID$(a$, 1, 0) = "x": PRINT a$: MID$(a$, 1) = a$: b$ = "": MID$(b$, 1) = "x"
LSET b$ = "x": PRINT "["; b$; "]": RSET b$ = "": c$ = "12345": LSET c$ = "": PRINT "["; c$; "]"
RESET: RUN "NOPE"
PRINT "chain": CHAIN "NOPE"
PRINT : END
H: PRINT " err"; ERR; : RESUME NEXT
