#!/bin/sh
# Compiles BASIC programs with BC16 (host build), links each object with the
# QBX LINK and runtime library (ref/QBX/LIB) in DOSBox, runs the programs
# and prints their output.
#
#   tests/cg/cgrun.sh [-k] [-r] [-l] FILE.BAS...
#
# For each file: "=== NAME" then the program's output (or the BC16 / LINK
# messages). FILE.in, if present, is the program's standard input, and
# FILE.opt holds BC16 switches (e.g. -X). A program that opens a file
# FOR ISAM runs with the PROISAMD TSR loaded. -k keeps the work directory
# and prints its path. -r links with the BASIC-16 runtime
# (build/rt/B16RT.LIB, or $B16RT) instead of QBX's. -l links with LINK16
# (build/dos/LINK16.EXE) instead of the QBX LINK.
# B16_TIME: seconds before DOSBox is stopped (60).
set -eu

keep=0
ownrt=0
linker=LINK
while :; do
    case "${1:-}" in
    -k) keep=1; shift ;;
    -r) ownrt=1; shift ;;
    -l) linker=LINK16; shift ;;
    *) break ;;
    esac
done
[ $# -ge 1 ] || { echo "usage: $0 [-k] [-r] [-l] FILE.BAS..." >&2; exit 2; }

root=$(cd "$(dirname "$0")/../.." && pwd)
qbx=$root/ref/QBX
bc16=${BC16:-$root/build/host/bc16}
[ -d "$qbx/BINB" ] || { echo "QBX not found in $qbx" >&2; exit 2; }

work=$(mktemp -d "${TMPDIR:-/tmp}/b16cg.XXXXXX")
[ $keep = 1 ] || trap 'rm -rf "$work"' EXIT

[ $linker = LINK16 ] && cp "$root/build/dos/LINK16.EXE" "$work/"
if [ $ownrt = 1 ]; then
    cp "${B16RT:-$root/build/rt/B16RT.LIB}" "$work/B16RT.LIB"
fi
names=
{
    printf '@ECHO OFF\r\n'
    printf 'SET PATH=D:\\BINB;D:\\BIN\r\n'
    printf 'SET LIB=D:\\LIB\r\n'
} > "$work/RUN.BAT"
for src in "$@"; do
    name=$(basename "$src" | sed 's/\.[^.]*$//' | tr a-z A-Z | cut -c1-8)
    names="$names $name"
    sed 's/\r*$/\r/' "$src" > "$work/$name.BAS"
    input=${src%.*}.in
    redir=
    if [ -f "$input" ]; then
        sed 's/\r*$/\r/' "$input" > "$work/$name.IN"
        redir=" < $name.IN"
    fi
    opts=
    [ -f "${src%.*}.opt" ] && opts=$(tr -d '\r\n' < "${src%.*}.opt")
    if ! (cd "$work" && "$bc16" $opts "$name.BAS" > "$name.BC" 2>&1); then
        continue
    fi
    {
        if [ $ownrt = 1 ]; then
            printf '%s /NOLOGO /NOD %s,,NUL,B16RT; > %s.LNK\r\n' "$linker" "$name" "$name"
        else
            printf '%s /NOLOGO %s,,NUL,; > %s.LNK\r\n' "$linker" "$name" "$name"
        fi
        printf 'IF ERRORLEVEL 1 GOTO N%s\r\n' "$name"
        isam=0
        grep -qi 'FOR *ISAM' "$src" && isam=1
        [ $isam = 1 ] && printf 'PROISAMD > NUL\r\n'
        if [ -f "${src%.*}.con" ]; then
            # on the console: the program writes the file RES
            printf '%s%s\r\nREN RES %s.OUT\r\n' "$name" "$redir" "$name"
        else
            printf '%s%s > %s.OUT\r\n' "$name" "$redir" "$name"
        fi
        [ $isam = 1 ] && printf 'PROISAMD /D > NUL\r\n'
        printf ':N%s\r\n' "$name"
    } >> "$work/RUN.BAT"
done
printf 'EXIT\r\n' >> "$work/RUN.BAT"

SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout "${B16_TIME:-60}" \
    dosbox -conf "$root/tests/dos/dosbox.conf" \
    -c "mount c \"$work\"" -c "mount d \"$qbx\"" -c "c:" -c "RUN.BAT" \
    > "$work/dosbox.log" 2>&1 || true

[ $keep = 1 ] && echo "work directory: $work" >&2
for name in $names; do
    echo "=== $name"
    if [ -f "$work/$name.OUT" ]; then
        tr -d '\r' < "$work/$name.OUT"
    else
        for f in BC LNK; do
            [ -f "$work/$name.$f" ] && tr -d '\r' < "$work/$name.$f"
        done
    fi
done
