' Integer and long arithmetic
DEFINT A-Z
A = 17: B = 5: C = -3
PRINT A + B; A - B; A * B; A \ B; A MOD B
PRINT -A; A * C; A \ C; A MOD C; C MOD B
PRINT A AND B; A OR B; A XOR B; NOT A; A EQV B; A IMP B
PRINT A = B; A <> B; A < B; A <= B; A > B; A >= B
PRINT (A + B) * (A - B) \ 3
D& = 100000: E& = -3
PRINT D& + E&; D& - E&; D& * E&; D& \ E&; D& MOD 7
PRINT D& AND 255; D& OR 1; D& XOR -1; NOT D&
PRINT D& > E&; D& = 100000; E& < -2
PRINT A + D&; D& * A; 40000 + A
PRINT ABS(C); ABS(-7&); SGN(C); SGN(0); SGN(A); SGN(E&); SGN(D&)
PRINT CINT(D& \ 1000); CLNG(A) * 100000
PRINT HEX$(255); HEX$(-1); OCT$(8); HEX$(D&)
X = 1.5: Y = 2.5
PRINT X; Y
L& = 65536 * 2
PRINT L&
