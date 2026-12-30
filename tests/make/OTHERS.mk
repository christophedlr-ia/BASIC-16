# a source alone, with the switches it needs
make TRAP
run TRAP
make TRAP.BAS
make /A TRAP.BAS
make /O:OPTS.PRJ TRAP
run TRAP
# a command line longer than DOS takes; a .MAK
make LONG
run LONG
make QB.MAK
run QB
# what is refused
make TWICE.PRJ
make WRONG.PRJ
make NOTHERE.PRJ
make NOTHERE.BAS
make /Q TRAP
