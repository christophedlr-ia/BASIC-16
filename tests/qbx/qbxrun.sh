#!/bin/sh
# Reference oracle: compiles and runs a BASIC program with the real QBX
# (PDS 7.1) toolchain inside DOSBox, to compare BASIC-16 against it.
#
#   tests/qbx/qbxrun.sh [-k] FILE.BAS [BC switches]
#
# Prints the program's stdout; FILE.in, if present, is its standard
# input. A program that opens a file FOR ISAM runs with the PROISAMD
# TSR loaded (PROISAM, the reduced TSR, cannot create tables). On a
# compile or link error, prints the
# BC/LINK logs and exits with 1. -k keeps the work directory (with the
# .OBJ and .EXE produced by QBX) and prints its path.
#
# Needs the QBX installation in ref/QBX (git-ignored, see the wiki page
# "QBX Reference").
set -eu

keep=0
if [ "${1:-}" = "-k" ]; then keep=1; shift; fi
[ $# -ge 1 ] || { echo "usage: $0 [-k] FILE.BAS [BC switches]" >&2; exit 2; }

root=$(cd "$(dirname "$0")/../.." && pwd)
qbx=$root/ref/QBX
[ -d "$qbx/BINB" ] || { echo "QBX not found in $qbx" >&2; exit 2; }

src=$1
shift
switches=${*:-/O}
name=$(basename "$src" | sed 's/\.[^.]*$//' | tr a-z A-Z | cut -c1-8)

work=$(mktemp -d "${TMPDIR:-/tmp}/b16qbx.XXXXXX")
[ $keep = 1 ] || trap 'rm -rf "$work"' EXIT
sed 's/\r*$/\r/' "$src" > "$work/$name.BAS"
# FILE.in next to FILE.BAS: the program's standard input (INPUT)
input=$(dirname "$src")/$(basename "$src" | sed 's/\.[^.]*$//').in
redir=
if [ -f "$input" ]; then
    sed 's/\r*$/\r/' "$input" > "$work/$name.IN"
    redir=" < $name.IN"
fi

{
    printf '@ECHO OFF\r\n'
    printf 'SET PATH=D:\\BINB;D:\\BIN\r\n'
    printf 'SET LIB=D:\\LIB\r\n'
    printf 'SET INCLUDE=D:\\SRC\r\n'
    printf 'BC %s %s.BAS; > BC.LOG\r\n' "$switches" "$name"
    printf 'IF ERRORLEVEL 1 GOTO END\r\n'
    printf 'LINK /NOLOGO %s,,NUL,; > LINK.LOG\r\n' "$name"
    printf 'IF ERRORLEVEL 1 GOTO END\r\n'
    isam=0
    grep -qi 'FOR *ISAM' "$src" && isam=1
    [ $isam = 1 ] && printf 'PROISAMD > NUL\r\n'
    if [ -f "${src%.*}.con" ]; then
        # on the console: the program writes its results to the file RES
        printf '%s%s\r\nREN RES OUT.TXT\r\n' "$name" "$redir"
    else
        printf '%s%s > OUT.TXT\r\n' "$name" "$redir"
    fi
    [ $isam = 1 ] && printf 'PROISAMD /D > NUL\r\n'
    printf ':END\r\n'
    printf 'EXIT\r\n'
} > "$work/RUN.BAT"

SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout "${B16_TIMEOUT:-120}" \
    dosbox -conf "$root/tests/dos/dosbox.conf" \
    -c "mount c \"$work\"" -c "mount d \"$qbx\"" -c "c:" -c "RUN.BAT" \
    > "$work/dosbox.log" 2>&1

[ $keep = 1 ] && echo "work directory: $work" >&2
if [ ! -f "$work/OUT.TXT" ]; then
    for f in BC.LOG LINK.LOG; do
        [ -f "$work/$f" ] && tr -d '\r' < "$work/$f"
    done
    exit 1
fi
tr -d '\r' < "$work/OUT.TXT"
