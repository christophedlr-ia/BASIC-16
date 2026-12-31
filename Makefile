# BASIC-16 build (GNU make + Open Watcom).
#
#   make            build the DOS and Linux host tools, the runtime
#   make dos        build build/dos/{BC16,LINK16,DBG16,UNITTEST}.EXE:
#                   32-bit programs in extended memory (DOS/32A extender)
#   make dos16      build build/dos16/{BC16,LINK16,UNITTEST,UNITTES2}.EXE:
#                   the same tools for real mode
#   make rt         build the runtime library build/rt/B16RT.LIB
#   make host       build build/host/{bc16,link16,unittest}
#   make test       run unit tests on the host
#   make dostest    run unit tests and tool tests in DOSBox
#   make samples    parse the QBX sample sources (needs ref/QBX)
#   make omfcheck   check OMF output with real linkers in DOSBox
#   make cgcheck    compile, link (QBX runtime) and run tests/cg programs
#   make rtcheck    the same with the BASIC-16 runtime (tests/rt/LIST),
#                   linked by LINK16
#   make qlbcheck   Quick Libraries loaded by QBX.EXE
#   make dbgcheck   debugging information (BC16 /ZI, LINK16 /CO)
#   make sescheck   sessions of the debugger DBG16
#   make idecheck   the IDE driven by recorded keys (tests/ide)
#   make makecheck  projects built by MAKE16
#   make dbgrun     the programs of rtcheck under DBG16
#   make linkcheck  cgcheck linked by LINK16 instead of the QBX LINK
#   make check      test + dostest + omfcheck + cgcheck + rtcheck + linkcheck
#   make clean

WATCOM ?= /opt/owatcom
export WATCOM
export PATH := $(WATCOM)/binl64:$(PATH)
export INCLUDE := $(WATCOM)/h

DOSDIR  := build/dos
DOS16DIR := build/dos16
HOSTDIR := build/host
RTDIR   := build/rt

# -ml large model, -w4 all warnings, -we warnings are errors,
# -xs C++ exceptions, -zq quiet.
CXXFLAGS_COMMON := -zq -w4 -we -xs -os
DOS_CXX  := wpp
DOS_CXXFLAGS := $(CXXFLAGS_COMMON) -bt=dos -ml -i=$(WATCOM)/h
DOS32_CXX := wpp386
DOS32_CXXFLAGS := $(CXXFLAGS_COMMON) -bt=dos -mf -i=$(WATCOM)/h
HOST_CXX := wpp386
HOST_CXXFLAGS := $(CXXFLAGS_COMMON) -bt=linux -i=$(WATCOM)/lh

COMMON_SRC := src/common/cmdline.cpp src/common/dbginfo.cpp src/common/include.cpp src/common/memory.cpp src/common/omf.cpp src/common/path.cpp \
              src/common/platform.cpp
# Compiler sources except main.cpp (also linked into the unit tests).
BC16_LIB_SRC := src/bc16/ast.cpp src/bc16/clsdecl.cpp src/bc16/diag.cpp src/bc16/keywords.cpp \
                src/bc16/lexer.cpp src/bc16/parser.cpp src/bc16/parsecls.cpp \
                src/bc16/sema.cpp src/bc16/semacls.cpp \
                src/bc16/source.cpp src/bc16/symtab.cpp src/bc16/types.cpp \
                src/bc16/codegen.cpp src/bc16/cgarr.cpp \
                src/bc16/cgio.cpp src/bc16/cgobj.cpp src/bc16/cgtry.cpp \
                src/bc16/cgdbg.cpp src/bc16/x86.cpp
BC16_SRC   := src/bc16/main.cpp $(BC16_LIB_SRC)
# The debugger: DOS only, except its map of the statements (unit tests)
DBG16_SRC := src/dbg16/main.cpp src/dbg16/commands.cpp src/dbg16/engine.cpp \
             src/dbg16/target.cpp src/dbg16/screens.cpp src/dbg16/srcmap.cpp \
             src/dbg16/number.cpp src/dbg16/vars.cpp src/dbg16/eval.cpp \
             src/dbg16/watch.cpp \
             src/bc16/types.cpp
# The development environment: 32 bits only
IDE16_LIB_SRC := src/ide/marks.cpp src/ide/commands.cpp src/ide/dialog.cpp src/ide/keys.cpp \
             src/ide/layout.cpp src/ide/messages.cpp src/ide/screen.cpp src/ide/syntax.cpp \
             src/ide/text.cpp src/ide/window.cpp src/ide/format.cpp src/ide/outline.cpp src/ide/theme.cpp src/ide/help.cpp
# (the parser of the compiler checks the lines)
IDE16_BC_SRC := src/bc16/ast.cpp src/bc16/diag.cpp src/bc16/keywords.cpp src/bc16/lexer.cpp \
             src/bc16/parsecls.cpp src/bc16/parser.cpp src/bc16/source.cpp
FMTTOOL_SRC := tests/ide/fmttool.cpp $(IDE16_LIB_SRC) $(IDE16_BC_SRC)
IDE16_SRC := src/ide/main.cpp src/common/spawn.cpp src/ide/app.cpp src/ide/dosdisp.cpp \
             src/ide/docs.cpp src/ide/draw.cpp src/ide/edit.cpp src/ide/disk.cpp \
             src/ide/menu.cpp src/ide/options.cpp \
             src/ide/projects.cpp src/ide/build.cpp src/ide/debug.cpp src/ide/stops.cpp src/ide/source.cpp src/ide/helpcmd.cpp src/make16/project.cpp \
             src/ide/script.cpp src/ide/ttydisp.cpp $(IDE16_LIB_SRC)
# Projects: the builder; the IDE shares project.cpp
MAKE16_LIB_SRC := src/make16/project.cpp src/make16/scan.cpp
MAKE16_SRC := src/make16/main.cpp src/make16/build.cpp src/bc16/clsdecl.cpp src/common/spawn.cpp $(MAKE16_LIB_SRC)
LINK16_SRC := src/link16/main.cpp src/link16/linkcmd.cpp src/link16/link.cpp src/link16/link2.cpp src/link16/quick.cpp
OMFTOOL_SRC := tests/omf/omftool.cpp src/bc16/types.cpp
# The unit tests: one program on the host, two under DOS, where one would
# not leave enough memory: UNITTEST (the compiler) and UNITTES2 (the rest)
UNIT2_TESTS := $(addprefix tests/unit/t_,cmdl.cpp dbg.cpp link.cpp num.cpp omf.cpp)
# (the IDE: 32 bits only)
UNIT3_TESTS := tests/unit/t_ide.cpp tests/unit/t_make.cpp tests/unit/t_text.cpp tests/unit/t_format.cpp tests/unit/t_help.cpp
UNIT2_LIB  := src/link16/linkcmd.cpp src/link16/link.cpp src/link16/link2.cpp src/link16/quick.cpp \
              src/dbg16/srcmap.cpp src/dbg16/number.cpp
UNIT1_SRC  := tests/unit/runner.cpp \
              $(filter-out $(UNIT2_TESTS) $(UNIT3_TESTS),$(wildcard tests/unit/t_*.cpp)) $(BC16_LIB_SRC)
UNIT2_SRC  := tests/unit/runner.cpp $(UNIT2_TESTS) $(UNIT2_LIB)
UNIT_SRC   := $(UNIT1_SRC) $(UNIT2_TESTS) $(UNIT2_LIB) $(UNIT3_TESTS) $(IDE16_LIB_SRC) $(MAKE16_LIB_SRC)

objs = $(addprefix $(1)/,$(addsuffix .obj,$(subst /,_,$(basename $(2)))))

DOS_COMMON  := $(call objs,$(DOS16DIR),$(COMMON_SRC))
DOS32_COMMON := $(call objs,$(DOSDIR),$(COMMON_SRC))
HOST_COMMON := $(call objs,$(HOSTDIR),$(COMMON_SRC))

.PHONY: all dos dos16 host rt test dostest samples omfcheck cgcheck rtcheck linkcheck mixcheck qlbcheck \
        dbgcheck sescheck dbgrun swaprun idecheck makecheck check clean

all: dos dos16 host rt

dos: $(DOSDIR)/BC16.EXE $(DOSDIR)/LINK16.EXE $(DOSDIR)/MAKE16.EXE $(DOSDIR)/DBG16.EXE $(DOSDIR)/IDE16.EXE $(DOSDIR)/IDE16.HLP $(DOSDIR)/UNITTEST.EXE
dos16: $(DOS16DIR)/BC16.EXE $(DOS16DIR)/LINK16.EXE $(DOS16DIR)/UNITTEST.EXE $(DOS16DIR)/UNITTES2.EXE
host: $(HOSTDIR)/bc16 $(HOSTDIR)/link16 $(HOSTDIR)/make16 $(HOSTDIR)/ide16 $(HOSTDIR)/IDE16.HLP $(HOSTDIR)/unittest $(HOSTDIR)/omftool $(HOSTDIR)/fmttool

# One compile rule per source, for each target. The literals of the unit
# tests are kept out of DGROUP (-zc), which they would fill.
define compile_rule
$(call objs,$(DOS16DIR),$(1)): $(1) $(wildcard src/*/*.h tests/unit/*.h) | $(DOS16DIR)
	$(DOS_CXX) $(DOS_CXXFLAGS) $(if $(filter tests/unit/%,$(1)),-zc) -fo=$$@ $$<
$(call objs,$(DOSDIR),$(1)): $(1) $(wildcard src/*/*.h tests/unit/*.h) | $(DOSDIR)
	$(DOS32_CXX) $(DOS32_CXXFLAGS) $(if $(filter src/dbg16/%,$(1)),-i=$(DOSDIR)) -fo=$$@ $$<
$(call objs,$(HOSTDIR),$(1)): $(1) $(wildcard src/*/*.h tests/unit/*.h) | $(HOSTDIR)
	$(HOST_CXX) $(HOST_CXXFLAGS) -fo=$$@ $$<
endef
$(foreach s,$(sort $(COMMON_SRC) $(BC16_SRC) $(LINK16_SRC) $(DBG16_SRC) $(IDE16_SRC) $(MAKE16_SRC) $(UNIT_SRC) $(OMFTOOL_SRC) $(FMTTOOL_SRC)),$(eval $(call compile_rule,$(s))))

comma := ,
empty :=
space := $(empty) $(empty)
filelist = $(subst $(space),$(comma),$(strip $(1)))

# wlink "system dos" uses the 16-bit runtime libraries matching -ml.
# The stack lives in DGROUP (64 KB with the static data): 16 KB, and large
# objects (Lexer, Parser, buffers) go to the heap, not the stack.
STACK := 16384
DOS_LINK  = wlink option quiet system dos option stack=$(STACK) name $@ file $(call filelist,$^)
HOST_LINK = wlink option quiet system linux name $@ file $(call filelist,$^)

# The extender is part of the .EXE (its licence asks for a mention in the
# documentation: README.md)
DOS32_LINK = wlink option quiet system dos32a option stub=$(WATCOM)/binw/dos32a.exe option stack=64k \
             name $@ file $(call filelist,$^)

$(DOSDIR)/BC16.EXE: $(call objs,$(DOSDIR),$(BC16_SRC)) $(DOS32_COMMON)
	$(DOS32_LINK)
$(DOSDIR)/LINK16.EXE: $(call objs,$(DOSDIR),$(LINK16_SRC)) $(DOS32_COMMON)
	$(DOS32_LINK)
$(DOSDIR)/MAKE16.EXE: $(call objs,$(DOSDIR),$(MAKE16_SRC)) $(DOS32_COMMON)
	$(DOS32_LINK)
# the real-mode part of the debugger: a binary image, as a list of bytes
$(DOSDIR)/trap.inc: src/dbg16/trap.asm | $(DOSDIR)
	wasm -q -0 -fo=$(DOSDIR)/trap.obj $<
	wlink option quiet disable 1014 format raw bin name $(DOSDIR)/trap.bin file $(DOSDIR)/trap.obj
	od -An -v -tu1 $(DOSDIR)/trap.bin | sed 's/  *\([0-9][0-9]*\)/\1,/g' > $@
$(DOSDIR)/src_dbg16_target.obj: $(DOSDIR)/trap.inc
$(DOSDIR)/DBG16.EXE: $(call objs,$(DOSDIR),$(DBG16_SRC)) \
                      $(filter-out %_omf.obj %_cmdline.obj,$(DOS32_COMMON))
	$(DOS32_LINK)
# (with the engine of the debugger)
$(DOSDIR)/IDE16.EXE: $(call objs,$(DOSDIR),$(IDE16_SRC) $(filter-out src/dbg16/main.cpp src/dbg16/commands.cpp,$(DBG16_SRC)) \
                      src/common/dbginfo.cpp src/common/platform.cpp src/common/path.cpp $(IDE16_BC_SRC))
	$(DOS32_LINK)
# the help, a text beside the program
$(DOSDIR)/IDE16.HLP: src/ide/ide16.hlp | $(DOSDIR)
	sed 's/$$/\r/' $< > $@
$(HOSTDIR)/IDE16.HLP: src/ide/ide16.hlp | $(HOSTDIR)
	cp $< $@
$(DOSDIR)/UNITTEST.EXE: $(call objs,$(DOSDIR),$(UNIT_SRC)) $(DOS32_COMMON)
	$(DOS32_LINK)

$(DOS16DIR)/BC16.EXE: $(call objs,$(DOS16DIR),$(BC16_SRC)) $(DOS_COMMON)
	$(DOS_LINK)
$(DOS16DIR)/LINK16.EXE: $(call objs,$(DOS16DIR),$(LINK16_SRC)) $(DOS_COMMON)
	$(DOS_LINK)
$(DOS16DIR)/UNITTEST.EXE: $(call objs,$(DOS16DIR),$(UNIT1_SRC)) $(DOS_COMMON)
	$(DOS_LINK)
$(DOS16DIR)/UNITTES2.EXE: $(call objs,$(DOS16DIR),$(UNIT2_SRC)) $(DOS_COMMON)
	$(DOS_LINK)

$(HOSTDIR)/bc16: $(call objs,$(HOSTDIR),$(BC16_SRC)) $(HOST_COMMON)
	$(HOST_LINK)
$(HOSTDIR)/link16: $(call objs,$(HOSTDIR),$(LINK16_SRC)) $(HOST_COMMON)
	$(HOST_LINK)
$(HOSTDIR)/make16: $(call objs,$(HOSTDIR),$(MAKE16_SRC)) $(HOST_COMMON)
	$(HOST_LINK)
$(HOSTDIR)/ide16: $(call objs,$(HOSTDIR),$(IDE16_SRC) src/common/platform.cpp src/common/path.cpp $(IDE16_BC_SRC))
	$(HOST_LINK)
$(HOSTDIR)/fmttool: $(call objs,$(HOSTDIR),$(FMTTOOL_SRC) src/common/platform.cpp src/common/path.cpp)
	$(HOST_LINK)
$(HOSTDIR)/omftool: $(call objs,$(HOSTDIR),$(OMFTOOL_SRC)) $(HOST_COMMON)
	$(HOST_LINK)
$(HOSTDIR)/unittest: $(call objs,$(HOSTDIR),$(UNIT_SRC)) $(HOST_COMMON)
	$(HOST_LINK)

# The runtime (src/rt): 16-bit C in the medium model (far code, near data
# in DGROUP), without Open Watcom's C library (-zl -zls), traceable stack
# frames (-of+: rt_caller() follows them), code in class BC_CODE (with the
# BASIC modules' code, before DGROUP).
RT_C   := $(wildcard src/rt/*.c)
RT_ASM := $(wildcard src/rt/*.asm)
RT_OBJ := $(patsubst src/rt/%,$(RTDIR)/%.obj,$(basename $(RT_C) $(RT_ASM)))
RT_CFLAGS := -zq -w4 -we -bt=dos -mm -0 -os -s -zl -zls -of+ \
             -nc=BC_CODE -nt=B16_TEXT -i=$(WATCOM)/h

rt: $(RTDIR)/B16RT.LIB

$(RTDIR)/%.obj: src/rt/%.c $(wildcard src/rt/*.h) | $(RTDIR)
	wcc $(RT_CFLAGS) -fo=$@ $<
$(RTDIR)/%.obj: src/rt/%.asm | $(RTDIR)
	wasm -q -0 -fo=$@ $<
$(RTDIR)/B16RT.LIB: $(RT_OBJ)
	rm -f $@
	wlib -q -n -b $@ $(addprefix +,$^)

$(DOSDIR) $(DOS16DIR) $(HOSTDIR) $(RTDIR):
	mkdir -p $@

test: $(HOSTDIR)/unittest
	$(HOSTDIR)/unittest

dostest: dos dos16 host rt
	tests/dos/run.sh $(DOSDIR)
	tests/dos/run.sh $(DOS16DIR)
	tests/dos/lowmem.sh $(DOS16DIR)

# Needs the QBX reference install in ref/QBX (not in git).
samples: $(HOSTDIR)/bc16
	tests/qbx/samples.sh $(HOSTDIR)/bc16

# OMF objects against dmpobj, wlink, QBX LINK (if ref/QBX) and DOSBox.
omfcheck: $(HOSTDIR)/omftool $(HOSTDIR)/link16
	tests/omf/omfcheck.sh $(HOSTDIR)

cgcheck: $(HOSTDIR)/bc16 $(DOSDIR)/BC16.EXE
	tests/cg/cgcheck.sh $(HOSTDIR) $(DOSDIR)

rtcheck: $(HOSTDIR)/bc16 $(HOSTDIR)/link16 $(DOSDIR)/LINK16.EXE $(RTDIR)/B16RT.LIB
	B16_LINK16=1 tests/rt/rtcheck.sh $(HOSTDIR) $(RTDIR)/B16RT.LIB $(DOSDIR)

# every program of rtcheck under DBG16, freely and stopped at each statement
dbgrun: host dos rt
	B16_LINK16=1 B16_DBG16=1 tests/rt/rtcheck.sh $(HOSTDIR) $(RTDIR)/B16RT.LIB $(DOSDIR)

# The IDE, driven by recorded keys and clicks
makecheck: host $(DOSDIR)/BC16.EXE $(DOSDIR)/LINK16.EXE $(DOSDIR)/MAKE16.EXE rt
	tests/make/makecheck.sh

idecheck: host dos rt
	tests/ide/fmtcheck.sh $(HOSTDIR) & p=$$!; tests/ide/hlpcheck.sh $(HOSTDIR); r=$$?; wait $$p && exit $$r
	tests/ide/idecheck.sh $(HOSTDIR) $(DOSDIR)

# The same, the debugger having a screen of its own
swaprun: host dos rt
	B16_SWAP=/SWAP B16_LINK16=1 B16_DBG16=1 tests/rt/rtcheck.sh $(HOSTDIR) $(RTDIR)/B16RT.LIB $(DOSDIR)

# (with the 16-bit tools; the other suites use the 32-bit ones)
linkcheck: $(HOSTDIR)/bc16 $(HOSTDIR)/link16 $(DOS16DIR)/BC16.EXE $(DOS16DIR)/LINK16.EXE
	B16_LINK16=1 tests/cg/cgcheck.sh $(HOSTDIR) $(DOS16DIR)

# mixed-language programs: C, assembly, QBX's add-on libraries, BC objects
mixcheck: host dos rt
	tests/mix/mixcheck.sh $(HOSTDIR) $(RTDIR)/B16RT.LIB $(DOSDIR)

# Quick Libraries made by LINK16, loaded by QBX.EXE
qlbcheck: host $(DOSDIR)/LINK16.EXE
	tests/qlb/qlbcheck.sh $(HOSTDIR) $(DOSDIR)

# Debugging information: BC16 /ZI, LINK16 /CO
dbgcheck: host dos rt
	tests/dbg/dbgcheck.sh $(HOSTDIR) $(RTDIR)/B16RT.LIB $(DOSDIR)

# Sessions of the debugger
sescheck: host dos rt
	tests/dbg16/ses.sh $(HOSTDIR) $(RTDIR)/B16RT.LIB $(DOSDIR)

check: test dostest omfcheck cgcheck rtcheck linkcheck mixcheck qlbcheck dbgcheck sescheck dbgrun swaprun idecheck makecheck

clean:
	rm -rf build
