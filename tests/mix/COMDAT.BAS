' C++ modules with COMDATs: the functions and the data that both define
' exist once
DECLARE FUNCTION part1% CDECL (BYVAL x AS INTEGER)
DECLARE FUNCTION part2% CDECL (BYVAL x AS INTEGER)
DECLARE FUNCTION total1& CDECL (BYVAL x AS LONG)
DECLARE FUNCTION total2& CDECL (BYVAL x AS LONG)
PRINT part1%(1); part2%(2); part1%(3)
PRINT total1&(10); total2&(100000); total1&(1)
