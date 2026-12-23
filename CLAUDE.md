# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project status

Early stage: no source code, build system or tests exist yet. When they are added, update the **Commands** section below (build, test, single test, DOSBox run).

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

## Wiki (must be kept up to date)

The GitHub wiki (`https://github.com/christophedlr-ia/BASIC-16.wiki.git`, written in **English**) is the project's documentation. Clone it into the scratchpad, edit, commit and push with git (`gh` is authenticated). Update it whenever something important changes: what is supported from QBX/VB6/VB7, compiler and linker internals, file formats (OMF, LIB, QLB, BI), calling conventions, build/test instructions, roadmap status.

## Commands

None yet.
