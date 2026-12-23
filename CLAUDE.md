# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project status

Phase 0 (skeleton) and steps 1.1 (lexer), 1.2 (parser), 1.3 (semantic analysis), 1.4 (OMF writer/reader), 1.5 (code generation, first subset), 1.6 (procedures, DEF FN), 1.7 (arrays, INPUT, DATA, COMMON), 1.8 (floating point, currency), 1.9 (error handling), 1.10 (files), 1.11 (fixed-length strings, PRINT USING, the remaining statements/functions), 1.12 (graphics, sound, event trapping), 1.13 (ISAM) and the QBX gap step (CALLS, SEG parameters, SIGNAL, BC's error positions and plain-statement argument checks) are done; the roadmap with step status is on the wiki page "Roadmap". BC16 compiles a source file (with `$INCLUDE`) to an OMF `.OBJ` laid out like BC 7.1's, which links with the **QBX** LINK and runtime (`BCL71ENR.LIB`) — our own runtime and LINK16 are later steps. Supported in code: INTEGER/LONG/SINGLE/DOUBLE/CURRENCY/STRING expressions and variables (also record elements; floating point as BC's 8087 emulator interrupts, CURRENCY through the runtime's `__aFcy*` helpers on the CPU stack), PRINT/LPRINT, IF/ELSEIF, FOR, DO, WHILE, SELECT CASE, GOTO/GOSUB/ON..GOTO, END/STOP/SYSTEM, CLS/LOCATE/COLOR/BEEP/SWAP, the common string and math functions, SUB/FUNCTION (BC's frame and calling convention, DECLARE CDECL/ALIAS), DEF FN, static/dynamic arrays (QBX descriptors, REDIM, ERASE, LBOUND/UBOUND, array parameters), INPUT/LINE INPUT, DATA/READ/RESTORE, COMMON (blank and named) error handling (ON [LOCAL] ERROR, RESUME, ERROR, ERR/ERL; `/E` and `/X` as in BC, with BC's statement table) and files (OPEN both forms, CLOSE, PRINT #/WRITE/INPUT #/LINE INPUT #, GET/PUT, SEEK, LOCK, WIDTH, KILL/NAME/directories, EOF/LOF/LOC/FREEFILE/INPUT$/DIR$…, FIELD), fixed-length strings (B$LDFS/B$ASSN, copied in and out as arguments), record assignment, PRINT USING, MKx$/CVx, MID$ statement, LSET/RSET and the system statements/functions (DATE$, PEEK/POKE, VARPTR, CLEAR, RUN, SHELL…), graphics (SCREEN with BC's `B$xxxUSED` driver externals, PSET/LINE/CIRCLE/PAINT/VIEW/WINDOW/PALETTE/GET/PUT/DRAW, POINT/PMAP), sound (SOUND/PLAY), event trapping (`/V`/`/W`: BC's event check routine after the module header, ON event GOSUB, event ON/OFF/STOP, EVENT ON/OFF) and ISAM (OPEN FOR ISAM with BC's TYPE description in BC_CN, INSERT/UPDATE/RETRIEVE/DELETE, MOVExxx, SEEKxx, indexes, transactions, BOF/GETINDEX$/SAVEPOINT/TEXTCOMP), CALLS and SEG parameters (ignored in a SUB definition, as BC does); SIGNAL gives BC's "Feature unavailable". The few remaining limits (e.g. CDECL functions of some types) are reported as "Not supported yet by the BASIC-16 code generator" and no object is written. `/E`/`/X` (errors) and `/V`/`/W` (events) as in BC; `/ZA` dumps the syntax tree, `/ZS` only checks (no object).

## Goal

BASIC-16 modernizes the BASIC available on MS-DOS: a **compiler and linker** that accepts **QBX (QuickBASIC Extended / Microsoft BASIC PDS 7.1)** as the baseline language, extended with **VB6/VB7 language structures**, producing **16-bit real-mode MS-DOS** programs.

Scope, in delivery order (work phase by phase; do not jump ahead):
1. **QBX baseline**: core syntax and QBX built-in statements/functions, compatible with QBX's `.BI` include files and its `.LIB` / `.QLB` libraries.
2. **VB6/VB7 extensions**: classes (top priority), `Try`/`Catch`/`Finally`, `As <type>` on function return values, user-defined types (`TYPE`) as function return values and parameters.

## Hard constraints

- **Language/toolchain**: C++ compiled with **Open Watcom** (installed in `/opt/owatcom`, `WATCOM=/opt/owatcom`; tools in `binl64`: `wpp` = 16-bit C++, `wpp386`/`owcc` = 32-bit/host, `wlink`, `wlib`; 16-bit libs in `lib286/`).
- **Two builds of the tools themselves**:
  - primary target: native **16-bit DOS** executables (`wpp`, large memory model) — the compiler/linker must fit in conventional memory (640 KB), so avoid designs that hold whole programs/ASTs in memory unnecessarily and avoid heavy STL use;
  - secondary: a **Linux host build** of the same sources for fast development and testing. Keep the code portable between both (no DOS-only APIs outside an isolated platform layer, watch `int` = 16 bits under `wpp`).
- **Object format**: **OMF** `.OBJ` / `.LIB`, to interoperate with C and ASM libraries (Open Watcom, MASM/TASM) and with QBX-produced objects/libraries. Calls into QBX libraries must follow the BASIC calling convention used by QBX.
- **QBX compatibility artifacts**: `.BI` (include files), `.LIB` (OMF libraries), `.QLB` (Quick Libraries — a linked image, not a plain OMF library; handling it is a research item).

## Testing

DOSBox (`dosbox`, `dosbox-x`) is installed: run DOS builds of the tools and the generated programs there to validate real behavior.

## QBX reference install (oracle)

`ref/QBX` holds a full QBX/PDS 7.1 install (`BINB/BC.EXE`, `LINK.EXE`, `LIB/*.LIB|*.QLB`, `SRC/*.BI` and samples, `HELP/`). It is **proprietary and git-ignored: never commit or publish it** (wiki pages may describe observed behavior, not copy its files). It was extracted from `/mnt/hgfs/F/Claude-OS-flat.vmdk` (FAT16 partition at byte offset 32256): `MTOOLS_SKIP_CHECK=1 mcopy -s -n -i IMG@@32256 ::/QBX ref/` on a copy of the image. That disk also boots Claude-OS, the user's MS-DOS reimplementation, usable as a second test OS.

- `tests/qbx/qbxrun.sh [-k] FILE.BAS [BC switches]` compiles and runs a program with the real BC+LINK in DOSBox and prints its output (or the BC/LINK diagnostics). Use it as the oracle for expected behavior, output and error messages. `-k` keeps the produced `.OBJ`/`.EXE`. A program that opens a file `FOR ISAM` is run with the `PROISAMD` TSR loaded (also by `cgrun.sh`/`cgcheck.sh`): ISAM is not linked into the program, and `PROISAM`, the reduced TSR, cannot create tables ("Feature unavailable").
- `/opt/owatcom/binl64/dmpobj FILE.OBJ` dumps OMF records (to study what BC emits); `build/host/omftool seg FILE.OBJ 1 OUT.BIN` + `ndisasm -b16 -e0x30 -o0x30 OUT.BIN` disassembles a module's code (after its 30h-byte header).
- Runtime decision: BASIC-16 ships **its own runtime**, but it must stay **compatible with QBX's** (same `B$...` entry points, data layout such as string descriptors, segment/group names, calling convention), so objects and libraries compiled by QBX link against it.

## Wiki (must be kept up to date)

The GitHub wiki (`https://github.com/christophedlr-ia/BASIC-16.wiki.git`, written in **English**) is the project's documentation. Clone it into the scratchpad, edit, commit and push with git (`gh` is authenticated). Update it whenever something important changes: what is supported from QBX/VB6/VB7, compiler and linker internals, file formats (OMF, LIB, QLB, BI), calling conventions, build/test instructions, roadmap status.

## Commands

GNU make drives Open Watcom (the Makefile sets `WATCOM`, `PATH`, `INCLUDE`):

- `make` — build both targets: `build/dos/{BC16,LINK16,UNITTEST}.EXE` (16-bit, large model) and `build/host/{bc16,link16,unittest}` (Linux, 32-bit ELF)
- `make test` — host unit tests; `build/host/unittest <name>` runs one test (name given to `TEST(name)`)
- `make dostest` — runs `UNITTEST.EXE` and every `tests/dos/cases/*.cmd` in headless DOSBox; `tests/dos/run.sh build/dos <case>` runs one case; `B16_KEEP=1` keeps the work dir in `/tmp/b16dos.*`
- `make omfcheck` — `tests/omf/omfcheck.sh`: objects written by `OmfWriter` (via `build/host/omftool gen`) must pass `dmpobj`, link with wlink and the QBX LINK, and run in DOSBox; `OmfReader` must read Open Watcom and BC 7.1 objects. `build/host/omftool dump FILE` lists records as our reader sees them
- `make cgcheck` — `tests/cg/cgcheck.sh`: every `tests/cg/NAME.BAS` is compiled by BC16, linked with the QBX LINK + runtime and run in DOSBox; its output must equal `NAME.out` (recorded once from the real BC with `tests/qbx/qbxrun.sh`), and `BC16.EXE` run under DOS must write byte-identical objects. Add a program + its oracle output for each new code generation feature. Optional companions: `NAME.in` (stdin, also used by `qbxrun.sh`/`cgrun.sh`), `NAME.opt` (BC16 switches written `-X`, since `/X` is a path on the host; record `NAME.out` with `qbxrun.sh NAME.BAS /X`), `NAME.QBM` / `NAME.QBP` (a module / main module compiled by the real BC and linked after / before NAME, to check BC16+BC objects together; `NAME.out` then comes from a BC-only build). `tests/cg/cgrun.sh [-k] FILE.BAS...` compiles, links and runs ad-hoc programs the same way
- `make check` — test + dostest + omfcheck + cgcheck
- `make samples` — runs BC16 on every QBX sample in `ref/QBX/SRC` (valid BC code): must report **0 unexpected errors** (only "not supported yet" statements are tolerated). Run it after any lexer/parser/sema change.

## Code layout and conventions

- `src/common/` — code shared by both tools (`omf.*`: `OmfWriter` writes one module, batching names/externals/publics, LEDATA ≤ 1024 bytes, `patch()` rewrites bytes already written, SEGDEF lengths patched in place at `finish()` so the output must be seekable; `OmfReader` reads records and decodes fixups incl. THREADs, and only counts bad checksums since BC 7.1 writes some FIXUPPs with a wrong one; `platform.*` isolates DOS/Unix differences; `cmdline.*` parses the Microsoft `BC`/`LINK` syntax: comma fields, `+`/space items, `/` or `-` switches, `;`)
- `src/bc16/` — compiler: `codegen.*` (code generation, called by Sema through `StmtSink` right after each statement is analyzed, while the symbols are alive; module layout, runtime entry points and calling convention copied from BC 7.1 /O, see wiki "Code Generation"; variables get a BC_DATA offset in `Symbol::addr` on first use), `x86.*` (`CodeBuf`: 8086 instruction encoder, buffer flushed to `OmfWriter`, labels with pending forward jumps patched in place or by an overwriting LEDATA), `sema.*` (semantic analysis, run on each line right after parsing: types every `Expr`, resolves names, folds constants, BC's semantic errors; see wiki "Semantics"), `symtab.*` (module and local hash tables, one heap block per symbol), `types.*` (types, operator result types, constant `Value`), `parser.*` (one logical line at a time, BC-style one-pass: block statements like FOR/NEXT are separate statements, nesting checked with a block stack; a name starts an implicit SUB call only if that SUB was DECLAREd/defined earlier), `ast.*` (syntax tree in a per-line `Arena`, S-expression dump used by tests and `/ZA`), `lexer.*` (QBX tokens, include stack for `$INCLUDE`, see wiki "Lexical Rules"), `kwlist.h` (X-macro list of reserved words, **kept in ASCII order** for binary search; every entry was verified against the real BC), `diag.*` (diagnostics, message texts copied from BC 7.1), `source.*` (line readers)
- `src/link16/` — linker driver
- `tests/unit/` — tiny self-registering framework (`test.h`); new `t_*.cpp` files are picked up by the Makefile automatically
- `tests/dos/cases/NAME.cmd|.out|.rc` — one DOS command line, its expected stdout, its expected exit code (0–9)
- Floating-point constants: round to SINGLE with `toSingle()` (types.h), never `(double)(float)x`, which the x87 host code may leave unrounded. Behaviour questions ("does BC accept X?") are settled by running the oracle (`tests/qbx/qbxrun.sh`), not from memory; record the finding in a unit test comment and on the wiki.
- Source and case file names must stay **8.3-compatible** (they are used under DOS).
- **DOS stack is 16 KB** and lives in DGROUP (64 KB shared with static data): never put big objects (Lexer, Parser, buffers) on the stack in code that runs under DOS — use the heap (far heap in the large model) or statics. A stack overflow there silently corrupts memory instead of failing (seen as garbage only in the DOS unit test run).
- Code is compiled with `-w4 -we` (warnings are errors). No heap-hungry STL; prefer fixed-size buffers. Avoid names that clash with POSIX headers on the host build (e.g. `NAME_MAX`).
- DOSBox quirks handled in `run.sh`: it does not return exit codes (captured via `IF ERRORLEVEL` + `GOTO`, since a redirection on an `IF` line truncates the file even when false), it upper-cases file names and command lines, and `0>` is parsed as a handle redirection.
