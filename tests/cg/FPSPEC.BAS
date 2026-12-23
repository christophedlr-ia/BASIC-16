' Infinities and NaNs with a coprocessor (compiled with /X): how they
' print, which functions give an error, conversions without overflow
' checks (as QBX's runtime with an 8087)
ON ERROR GOTO H
Z# = 0: P# = 1 / Z#: Q# = Z# / Z#: N# = -P#
BG# = 1D300: TH! = 1000
C@ = 1E10: PRINT "a"; CINT(C@)
PRINT "wb"; CLNG(C@ * 1000)
I% = C@: PRINT "c"; I%
D@ = 9E14: D@ = D@ + D@: PRINT "d"; D@
D@ = 9E14: D@ = D@ * 100: PRINT "e"; D@
PRINT "wf"; EXP(N#)
PRINT "wg"; LOG(P#)
PRINT "wh"; SQR(P#)
PRINT "wi"; ATN(P#)
PRINT "wj"; COS(P#)
PRINT "wk"; TAN(P#)
PRINT "wl"; INT(P#)
PRINT "wm"; FIX(Q#)
PRINT "wn"; SGN(Q#)
PRINT "wo"; P# ^ 2
PRINT "wp"; 2 ^ P#
X# = 10: PRINT "q"; X# ^ 400
X# = 0: PRINT "r"; X# ^ -1
X# = -8: PRINT "s"; X# ^ (1 / 3)
PRINT "wt"; LOG(-1#)
PRINT "wu"; SIN(BG#)
PRINT "wv"; EXP(TH!)
X! = 10: PRINT "w"; X! ^ 50
PRINT "wx"; CSNG(BG#)
PRINT "wy"; ABS(N#); -Q#
PRINT "wz"; LOG(Q#); SQR(Q#); EXP(Q#)
F! = 3E9: PRINT "A"; CLNG(F!)
PRINT "wB"; FIX(BG#); INT(-BG#)
PRINT "wC"; CCUR(BG#)
PRINT "wD"; ATN(Q#); SIN(Q#)
S! = 0: PRINT "a"; S! ^ -1
I% = 0: PRINT "b"; I% ^ -1
PRINT "vc"; Z# ^ -.5
PRINT "vd"; EXP(Q#)
PRINT "ve"; SQR(Q#)
PRINT "vf"; P# ^ 0
PRINT "vg"; Q# ^ 2
PRINT "vh"; 2 ^ Q#
PRINT "vi"; N# ^ 3
PRINT "vj"; 1 ^ P#
PRINT "vk"; .5 ^ P#
PRINT "vl"; 2 ^ N#
PRINT "vm"; P# ^ -1
PRINT "vn"; P# ^ .5
X# = 10: PRINT "o"; X# ^ -400
X# = 1D200: PRINT "p"; X# ^ 1.5
PRINT "vq"; CINT(Q#); CLNG(P#)
PRINT "vr"; SIN(1D18); COS(1D19)
PRINT "vs"; SQR(N#)
PRINT "vt"; 1 / P#; P# - P#
PRINT "vu"; ATN(1D300)
S! = 2: PRINT "v"; S! ^ 200
PRINT "vw"; EXP(709); EXP(710)
PRINT "ua"; Z# ^ .5
PRINT "ub"; Q# ^ -1
PRINT "uc"; Q# ^ 0
X# = -2: PRINT "d"; X# ^ 1D10
PRINT "ue"; X# ^ 3D9
PRINT "uf"; X# ^ -3D9
X# = .5: PRINT "g"; X# ^ -3000
Z# = 0: P# = 1 / Z#: N# = -P#: Q# = Z# / Z#: R# = -Q#
PRINT P#; N#; Q#; R#
PRINT STR$(P#); STR$(N#); STR$(Q#); STR$(R#); "|"
ZS! = 0: PS! = 1 / ZS!: NS! = -PS!: QS! = ZS! / ZS!: RS! = -QS!
PRINT PS!; NS!; QS!; RS!
F! = 40000: I% = F!: PRINT I%
F! = -40000: I% = F!: PRINT I%
G# = 1D20: L& = G#: PRINT L&
END
H: PRINT "err"; ERR: RESUME NEXT
