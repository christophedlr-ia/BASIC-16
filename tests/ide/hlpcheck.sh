#!/bin/sh
# The help of the IDE (src/ide/ide16.hlp): every reserved word has its page,
# every link leads to one, and every example is a program that compiles,
# links and, under DOS, prints what the page says.
#
#   tests/ide/hlpcheck.sh [HOSTDIR]
#
# (Examples without output wait for keys, draw or play: only built.)
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
host=$(cd "${1:-$root/build/host}" && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/b16hlp.XXXXXX")
[ "${B16_KEEP:-0}" = 1 ] && echo "work directory: $work" || \
    trap 'rm -rf "$work"' EXIT
fail=0 pass=0
"$host/fmttool" help "$root/src/ide/ide16.hlp" "$work" || fail=1
cd "$work"
printf '@ECHO OFF\r\n' > RUN.BAT
for f in H*.BAS; do
    n=${f%.BAS}
    if ! "$host/bc16" -X -V "$n;" > "$n.LOG" 2>&1 || ! LIB="$root/build/rt" \
        "$host/link16" -NOD "$n,,,B16RT;" >> "$n.LOG" 2>&1 || [ ! -f "$n.EXE" ]
    then
        echo "FAIL $n: not built"; cat "$f"; grep -i error "$n.LOG" | head -5
        fail=1
    elif [ -f "$n.WANT" ]; then
        printf '%s > %s.OUT\r\n' "$n" "$n" >> RUN.BAT
    else
        pass=$((pass + 1))
    fi
done
printf 'EXIT\r\n' >> RUN.BAT
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 100 \
    dosbox -conf "$root/tests/dos/dosbox.conf" -c "mount c \"$work\"" \
    -c "c:" -c "RUN.BAT" > dosbox.log 2>&1 || echo "DOSBox failed or timed out"
for f in H*.WANT; do
    n=${f%.WANT}
    [ -f "$n.EXE" ] || continue
    tr -d '\r' < "$n.OUT" 2> /dev/null | sed 's/ *$//' > "$n.GOT" || :
    if diff "$f" "$n.GOT" > "$n.DIFF"; then
        pass=$((pass + 1))
    else
        echo "FAIL $n: another output"; cat "$n.BAS" "$n.DIFF"; fail=1
    fi
done
echo "help: $pass programs passed"
exit $fail
