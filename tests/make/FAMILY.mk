make FAM
run FAMILY
make FAM.PRJ
# only the text of a method: the others are not compiled
copy CHILD2.CLS CHILD.CLS
make FAM
run FAMILY
# its declaration
copy CHILD3.CLS CHILD.CLS
make FAM
run FAMILY
# errors: the others are compiled, nothing is linked
copy BAD.CLS PARENT.CLS
make FAM
run FAMILY
make /C:PARENT.CLS FAM
make /C:NOTES.TXT FAM
