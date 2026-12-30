'$INCLUDE: 'FINANC.BI'
PRINT USING "######.####"; FV#(.01#, 12#, -100#, 0#, 0, st%); st%
PRINT USING "######.####"; Pmt#(.01#, 12#, 1000#, 0#, 0, st%); st%
