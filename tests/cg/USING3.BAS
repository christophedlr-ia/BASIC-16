ON ERROR GOTO H
PRINT USING "[##.####################]"; 1 / 3#; 1D-10; 1D-20; 1.5D-19
PRINT USING "[##.##]"; 1D-30; .00499999999999999999#; .994999999999999999#
PRINT USING "[##################.##]"; 123456789012345.675#; 12345678901234.565#
PRINT USING "[**]"; -5; "x"
PRINT USING "[**,###]"; 1234; 5
PRINT USING "[$$,###]"; 1234; 5
PRINT USING "[**$,###]"; 1234; 5
PRINT USING "[**.]"; 5; 0
PRINT USING "[$$.]"; 5; 0
PRINT USING "[+$$.##]"; 5; 0
PRINT USING "[+**$.##]"; 5; -5
PRINT USING "[##,.##,]"; 5; 5
PRINT USING "[##.##,]"; 5
PRINT USING "[##.,#]"; 5
PRINT USING "[+##+]"; 5; -5
PRINT USING "[+##-]"; 5; -5
PRINT USING "[##.##+-]"; 5; -5
PRINT USING "[##^^^^+]"; 5; -5
PRINT USING "[**##^^^^]"; 5; -5
PRINT USING "[$$##^^^^]"; 5; -5
PRINT USING "[##,###^^^^]"; 5; -51234
PRINT USING "[#^^^^]"; 5; -5; 0
PRINT USING "[+#^^^^]"; 5; -5; 0
PRINT USING "[.#^^^^]"; 5; .05
PRINT USING "[#.^^^^]"; 5; .05
PRINT USING "[##.###############^^^^]"; 1 / 3#; 2 / 3#; 1 / 3
PRINT USING "[##.##^^^^]"; 1D+100; 1D-100; 99.99; .9999999
PRINT USING "[_"; "x"
PRINT USING "[\"; "x"
PRINT USING "[\ "; "x"
PRINT USING "[__]&"; "x"
PRINT USING "[##_"; 1
PRINT USING "a&b"; "x", "y"; "z"; : PRINT "|"
PRINT USING "a"; "x"; : PRINT "|"
PRINT "abc", : PRINT USING "##"; 1, 2; : PRINT , "z"
PRINT STRING$(75, "x"); : PRINT USING "## "; 1; 2; 3; 4; 5
PRINT STRING$(75, "x"); : PRINT USING "&"; "abcdefghijk"
PRINT STRING$(75, "x"); : PRINT USING "literal ##"; 5
END
H: PRINT " err"; ERR; : RESUME NEXT
