' PRINT USING
ON ERROR GOTO H
PRINT USING "[##]"; -1; 100; .5; -.4
PRINT USING "[.##]"; .125; 1; -.5; .005
PRINT USING "[#.##]"; .125; .135; .145; 2.675; 2.675#; 1D+20
PRINT USING "[+##]"; 5; -5; 0
PRINT USING "[##+]"; 5; -5; 0
PRINT USING "[##-]"; 5; -5; 123
PRINT USING "[##.#-]"; -.01; .04
PRINT USING "[**##]"; 5; -5; 12345
PRINT USING "[**.##]"; 5; .5
PRINT USING "[$$##]"; 5; -5; 1234; 12345
PRINT USING "[**$##.#]"; 5; -5; 12345
PRINT USING "[+$$##]"; 5; -5
PRINT USING "[$$##-]"; 5; -5
PRINT USING "[+**##]"; 5; -5
PRINT USING "[##^^^^]"; 1234; -1234; 0; .00012
PRINT USING "[#.##^^^^]"; 1234; -1234; 0; .00012; 9.999
PRINT USING "[.##^^^^]"; 1234; -1234; 0
PRINT USING "[##.##^^^^^]"; 1234; 1D+100; 1D-100
PRINT USING "[+.##^^^^]"; 1234; -.5
PRINT USING "[##.##^^^^-]"; -1234
PRINT USING "[##^^^]"; 5
PRINT USING "[##^^^^^^]"; 5
PRINT USING "[#,###]"; 1234; 123; 12345
PRINT USING "[####,]"; 1234; 1234567
PRINT USING "[####,.##]"; 1234; 12.5
PRINT USING "[#,#]"; 1234; 12
PRINT USING "[########,]"; 1234567; -1234567
PRINT USING "[#####.]"; 1.5; 2.5
PRINT USING "[#.#.#]"; 1; 2
PRINT USING "[!]"; "abc"; ""
PRINT USING "[\\]"; "abc"; "a"
PRINT USING "[\   \]"; "abcdefgh"; "a"; ""
PRINT USING "[\ab\]"; "abcdefgh"
PRINT USING "[&]"; "abc"; ""
PRINT USING "a_!b_"; 1
PRINT USING "_a##_"; 1
PRINT USING "abc"; 1
PRINT USING ""; 1
PRINT USING "##"; "a"
PRINT USING "&"; 1
PRINT USING "! ##"; "a"; 1; "b"
PRINT USING "## a & b"; 1
PRINT USING "x##y##z"; 1; 2; 3
PRINT USING "x##y##z"; 1; 2;
PRINT USING "x##y##z"; 1, 2, 3
PRINT USING "###################"; 1234567890123456
PRINT USING "#####.##############"; 3.14159265358979#; 3.14159; .1
PRINT USING "##.##"; 1.5@; -.005@; .005@; 12345.6789@
PRINT USING "$##"; 5
PRINT USING "*##"; 5
PRINT USING "*#$#"; 5
PRINT USING "$$.##"; .5; 5
PRINT USING "**"; 5; 50
PRINT USING "$$"; 5; 50
PRINT USING "**$"; 5; 50
PRINT USING "+"; 5
PRINT USING "+a##"; 5
PRINT USING "-##"; 5; -5
PRINT USING ".a##"; 5
PRINT USING "#%"; 5
PRINT USING "########################"; 1D+20; 1D+23
PRINT USING "##.####"; 1 / 3; 2 / 3#
PRINT USING "#########.#######"; 16777216.1#; 100000000!
PRINT USING "#"; 1&; 32000; .6; .5; 1.5; 2.5
PRINT USING "+.#"; -.04; .04
PRINT USING "#.#"; -.04; -.05
PRINT USING "#,###,###.##"; 1234567.891#; 1; 0
PRINT USING "**#,###.##"; 1234.5; 1; -1
PRINT USING "**$#,###.##"; 1234.5; 1; -1
PRINT USING "##"; 1; : PRINT "after"
PRINT USING "##"; 1, : PRINT "after"
PRINT USING "\ \"; "abcd", "ef"
PRINT USING "###.##^^^^"; 12345; 0; 1
PRINT USING "########################################"; 5
PRINT : END
H: PRINT " err"; ERR; : RESUME NEXT
