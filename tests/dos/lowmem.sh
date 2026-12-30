#!/bin/sh
# The 16-bit BC16 and LINK16 with less and less memory: each run must end,
# and give the right file or say that the memory is full.
#
#   tests/dos/lowmem.sh [DOS16DIR]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
dos=$(cd "${1:-$root/build/dos16}" && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/b16mem.XXXXXX")
[ "${B16_KEEP:-0}" = 1 ] && echo "work directory: $work" || \
    trap 'rm -rf "$work"' EXIT
export WATCOM=${WATCOM:-/opt/owatcom}
PATH=$WATCOM/binl64:$PATH
export INCLUDE=$WATCOM/h
(cd "$work" && cp "$here/eat.c" . && wcc -zq -ms -bt=dos eat.c &&
    wlink option quiet system dos name EAT.EXE file eat.o)
sed 's/\r*$/\r/' "$root/tests/cg/VBCLASS.BAS" > "$work/P.BAS"
(cd "$work" && "$root/build/host/bc16" P.BAS > /dev/null && mv P.OBJ OK.OBJ &&
    cp "$root/build/rt/B16RT.LIB" . &&
    "$root/build/host/link16" -NOLOGO -NOD "OK,P.EXE,NUL,B16RT;" > /dev/null &&
    mv P.EXE OK.EXE)
{
    printf '@ECHO OFF\r\n'
    for k in ${B16_SIZES:-60 100 140 180 220 260 300 310 320 330 340 345 350 360 370 380 400 440}; do
        printf 'EAT %s E:\\BC16 P.BAS,P%s; > C%s.TXT\r\n' $k $k $k
        printf 'EAT %s E:\\LINK16 /NOLOGO /NOD OK,L%s.EXE,NUL,B16RT; > L%s.TXT\r\n' $k $k $k
    done
    printf 'EXIT\r\n'
} > "$work/RUN.BAT"
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 100 \
    dosbox -conf "$here/dosbox.conf" -c "mount c \"$work\"" \
    -c "mount e \"$dos\"" -c "c:" -c "RUN.BAT" > "$work/dosbox.log" 2>&1 ||
    echo "DOSBox failed or timed out"
pass=0 full=0 fail=0
# (-1: DOS cannot load it; 1 and no output: the start of the C library, whose
# message goes to the screen)
tr -d '\r' < "$work/EAT.TXT" > "$work/res"
while read -r k prog rc; do
    case $prog in
    *BC16) txt=C$k.TXT; out=P$k.OBJ; good=OK.OBJ ;;
    *) txt=L$k.TXT; out=L$k.EXE; good=OK.EXE ;;
    esac
    if [ "$rc" = 0 ] && cmp -s "$work/$out" "$work/$good"; then
        pass=$((pass + 1))
    elif [ "$rc" != 0 ] && { [ "$rc" = -1 ] ||
            { [ "$rc" = 1 ] && [ ! -s "$work/$txt" ]; } ||
            grep -qi "out of memory\|not enough memory" "$work/$txt"; }; then
        full=$((full + 1))
    else
        echo "FAIL $prog with $k KB: exit code $rc"; tail -4 "$work/$txt"
        fail=1
    fi
done < "$work/res"
runs=$(grep -c '^EAT' "$work/RUN.BAT")
[ $((pass + full)) = "$runs" ] || { [ $fail = 1 ] || echo "FAIL: only $((pass + full)) of $runs runs ended"; fail=1; }
echo "low memory: $pass worked, $full were refused for lack of memory"
exit $fail
