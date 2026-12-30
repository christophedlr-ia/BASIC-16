'$INCLUDE: 'DATIM.BI'
'$INCLUDE: 'FORMAT.BI'
d# = DateSerial#(1990, 5, 17)
PRINT d#; Year&(d#); Month&(d#); Day&(d#); Weekday&(d#)
PRINT FormatD$(1234.567#, "#,##0.00")
PRINT FormatD$(d#, "yyyy-mm-dd")
FOR i% = 1 TO 6
  READ v#
  PRINT FormatD$(v#, "0.00E+00"); " "; FormatD$(v#, "#,##0.000;(#,##0.000)"); " "; FormatD$(v#, "0%")
NEXT
DATA 0, -1234.5678, 0.000123, 99999.9996, 123456789.125, -0.5
PRINT FormatI$(-42, "0000"); FormatL$(1234567, "#,###"); " "; FormatS$(2.5, "0.00"); " "; FormatC$(1234.5678@, "$#,##0.0000")
PRINT FormatD$(DateValue#("17-May-1990") + TimeValue#("14:05:09"), "dddd d mmmm yyyy hh:mm:ss AM/PM")
