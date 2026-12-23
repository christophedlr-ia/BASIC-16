# BASIC-16 build (GNU make + Open Watcom).
#
#   make            build DOS 16-bit and Linux host tools
#   make dos        build build/dos/{BC16,LINK16,UNITTEST}.EXE
#   make host       build build/host/{bc16,link16,unittest}
#   make test       run unit tests on the host
#   make dostest    run unit tests and tool tests in DOSBox
#   make samples    parse the QBX sample sources (needs ref/QBX)
#   make omfcheck   check OMF output with real linkers in DOSBox
#   make cgcheck    compile, link (QBX runtime) and run tests/cg programs
#   make check      test + dostest + omfcheck + cgcheck
#   make clean

WATCOM ?= /opt/owatcom
export WATCOM
export PATH := $(WATCOM)/binl64:$(PATH)
export INCLUDE := $(WATCOM)/h

DOSDIR  := build/dos
HOSTDIR := build/host

# -ml large model, -w4 all warnings, -we warnings are errors,
# -xs C++ exceptions, -zq quiet.
CXXFLAGS_COMMON := -zq -w4 -we -xs -os
DOS_CXX  := wpp
DOS_CXXFLAGS := $(CXXFLAGS_COMMON) -bt=dos -ml -i=$(WATCOM)/h
HOST_CXX := wpp386
HOST_CXXFLAGS := $(CXXFLAGS_COMMON) -bt=linux -i=$(WATCOM)/lh

COMMON_SRC := src/common/cmdline.cpp src/common/omf.cpp src/common/path.cpp \
              src/common/platform.cpp
# Compiler sources except main.cpp (also linked into the unit tests).
BC16_LIB_SRC := src/bc16/ast.cpp src/bc16/diag.cpp src/bc16/keywords.cpp \
                src/bc16/lexer.cpp src/bc16/parser.cpp src/bc16/sema.cpp \
                src/bc16/source.cpp src/bc16/symtab.cpp src/bc16/types.cpp \
                src/bc16/codegen.cpp src/bc16/x86.cpp
BC16_SRC   := src/bc16/main.cpp $(BC16_LIB_SRC)
LINK16_SRC := src/link16/main.cpp
OMFTOOL_SRC := tests/omf/omftool.cpp
UNIT_SRC   := tests/unit/runner.cpp $(wildcard tests/unit/t_*.cpp) $(BC16_LIB_SRC)

objs = $(addprefix $(1)/,$(addsuffix .obj,$(subst /,_,$(basename $(2)))))

DOS_COMMON  := $(call objs,$(DOSDIR),$(COMMON_SRC))
HOST_COMMON := $(call objs,$(HOSTDIR),$(COMMON_SRC))

.PHONY: all dos host test dostest samples omfcheck cgcheck check clean

all: dos host

dos: $(DOSDIR)/BC16.EXE $(DOSDIR)/LINK16.EXE $(DOSDIR)/UNITTEST.EXE
host: $(HOSTDIR)/bc16 $(HOSTDIR)/link16 $(HOSTDIR)/unittest $(HOSTDIR)/omftool

# One compile rule per source, for each target.
define compile_rule
$(call objs,$(DOSDIR),$(1)): $(1) $(wildcard src/*/*.h tests/unit/*.h) | $(DOSDIR)
	$(DOS_CXX) $(DOS_CXXFLAGS) -fo=$$@ $$<
$(call objs,$(HOSTDIR),$(1)): $(1) $(wildcard src/*/*.h tests/unit/*.h) | $(HOSTDIR)
	$(HOST_CXX) $(HOST_CXXFLAGS) -fo=$$@ $$<
endef
$(foreach s,$(sort $(COMMON_SRC) $(BC16_SRC) $(LINK16_SRC) $(UNIT_SRC) $(OMFTOOL_SRC)),$(eval $(call compile_rule,$(s))))

comma := ,
empty :=
space := $(empty) $(empty)
filelist = $(subst $(space),$(comma),$(strip $(1)))

# wlink "system dos" uses the 16-bit runtime libraries matching -ml.
# The stack lives in DGROUP (64 KB with the static data): 16 KB, and large
# objects (Lexer, Parser, buffers) go to the heap, not the stack.
DOS_LINK  = wlink option quiet system dos option stack=16384 name $@ file $(call filelist,$^)
HOST_LINK = wlink option quiet system linux name $@ file $(call filelist,$^)

$(DOSDIR)/BC16.EXE: $(call objs,$(DOSDIR),$(BC16_SRC)) $(DOS_COMMON)
	$(DOS_LINK)
$(DOSDIR)/LINK16.EXE: $(call objs,$(DOSDIR),$(LINK16_SRC)) $(DOS_COMMON)
	$(DOS_LINK)
$(DOSDIR)/UNITTEST.EXE: $(call objs,$(DOSDIR),$(UNIT_SRC)) $(DOS_COMMON)
	$(DOS_LINK)

$(HOSTDIR)/bc16: $(call objs,$(HOSTDIR),$(BC16_SRC)) $(HOST_COMMON)
	$(HOST_LINK)
$(HOSTDIR)/link16: $(call objs,$(HOSTDIR),$(LINK16_SRC)) $(HOST_COMMON)
	$(HOST_LINK)
$(HOSTDIR)/omftool: $(call objs,$(HOSTDIR),$(OMFTOOL_SRC)) $(HOST_COMMON)
	$(HOST_LINK)
$(HOSTDIR)/unittest: $(call objs,$(HOSTDIR),$(UNIT_SRC)) $(HOST_COMMON)
	$(HOST_LINK)

$(DOSDIR) $(HOSTDIR):
	mkdir -p $@

test: $(HOSTDIR)/unittest
	$(HOSTDIR)/unittest

dostest: dos
	tests/dos/run.sh $(DOSDIR)

# Needs the QBX reference install in ref/QBX (not in git).
samples: $(HOSTDIR)/bc16
	tests/qbx/samples.sh $(HOSTDIR)/bc16

# OMF objects against dmpobj, wlink, QBX LINK (if ref/QBX) and DOSBox.
omfcheck: $(HOSTDIR)/omftool
	tests/omf/omfcheck.sh $(HOSTDIR)

cgcheck: $(HOSTDIR)/bc16 $(DOSDIR)/BC16.EXE
	tests/cg/cgcheck.sh $(HOSTDIR) $(DOSDIR)

check: test dostest omfcheck cgcheck

clean:
	rm -rf build
