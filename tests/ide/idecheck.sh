#!/bin/sh
# The IDE driven by recorded keys and clicks: NAME.key (src/ide/script.cpp)
# must give the screens of NAME.scr, on the host and under DOS (DOSBox),
# where they are really shown and read again from the video memory ("check").
#
#   tests/ide/idecheck.sh [-r] [HOSTDIR [DOSDIR]]
#
# NAME.opt: switches of IDE16; NAME.ini: the options to begin with, NAME.ino:
# those written at the end; files/NAME: the test runs in a copy of it;
# NAME.dos: the screens under DOS, if they are others (programs only run
# there); NAME.con: under DOS, the console is not redirected, so that what a
# program prints is on its screen. -r writes NAME.scr and NAME.ino from the
# host, NAME.dos from DOS (to be checked by hand). B16_ONLY="NAME ..." runs
# only these. In B16_JOBS (4) parts at the same time (tests/shards.sh).
set -eu
B16_JOBS=${B16_JOBS:-4}
. "$(dirname "$0")/../shards.sh"
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
record=0
[ "${1:-}" = -r ] && { record=1; shift; }
host=$(cd "${1:-$root/build/host}" && pwd)
dos=$(cd "${2:-$root/build/dos}" && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/b16ide.XXXXXX")
[ "${B16_KEEP:-0}" = 1 ] && echo "work directory: $work" || \
    trap 'rm -rf "$work"' EXIT
mkdir "$work/HOST" "$work/DOS"
names=
printf '@ECHO OFF\r\nSET LIB=F:\\\r\n' > "$work/DOS/RUN.BAT"
for f in "$here"/*.key; do
    n=$(basename "$f" .key)
    ! shard_skip "$n" || continue
    names="$names $n"
    opt= ini=
    [ ! -f "$here/$n.opt" ] || opt=$(cat "$here/$n.opt")
    if [ -f "$here/$n.ini" ]; then
        cp "$here/$n.ini" "$work/HOST/$n.INI"
        sed 's/$/\r/' "$here/$n.ini" > "$work/DOS/$n.INI"
        ini=1
    fi
    up=
    if [ -d "$here/files/$n" ]; then
        cp -r "$here/files/$n" "$work/HOST/$n"
        cp -r "$here/files/$n" "$work/DOS/$n"
        up=../
        printf 'CD %s\r\n' "$n" >> "$work/DOS/RUN.BAT"
    fi
    (cd "$work/HOST/${up:+$n}" && LIB="$root/build/rt" timeout 20 "$host/ide16" $opt ${ini:+"-INI:$work/HOST/$n.INI"} \
        "-KEYS:$f" \
        "-OUT:$work/HOST/$n.SCR" > "$work/HOST/$n.LOG" 2>&1) || echo "exit $?" >> "$work/HOST/$n.LOG"
    if [ $record = 1 ]; then
        cp "$work/HOST/$n.SCR" "$here/$n.scr"
        [ ! -f "$here/$n.ini" ] || cp "$work/HOST/$n.INI" "$here/$n.ino"
    fi
    sed 's/$/\r/' "$f" > "$work/DOS/$n.KEY"
    log="> C:\\$n.LOG"
    [ ! -f "$here/$n.con" ] || { log=; : > "$work/DOS/$n.LOG"; }
    printf 'E:\\IDE16 %s%s /KEYS:C:\\%s.KEY /OUT:C:\\%s.SCR %s\r\n' \
        "$(echo "$opt" | sed 's/-\([A-Z]\)/\/\1/g')" \
        "${ini:+ /INI:C:\\$n.INI}" "$n" "$n" "$log" \
        >> "$work/DOS/RUN.BAT"
    [ -z "$up" ] || printf 'CD ..\r\n' >> "$work/DOS/RUN.BAT"
done
printf 'EXIT\r\n' >> "$work/DOS/RUN.BAT"
[ -n "$names" ] || { echo "IDE: 0 passed"; exit 0; }

# (DOSBox SVN's dynamic core crashes when a 32-bit program has run five others)
sed 's/^core=.*/core=normal/' "$root/tests/dos/dosbox.conf" > "$work/dosbox.conf"
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 100 \
    dosbox -conf "$work/dosbox.conf" -c "mount c \"$work/DOS\"" \
    -c "mount e \"$dos\"" -c "mount f \"$root/build/rt\"" \
    -c "c:" -c "RUN.BAT" > "$work/dosbox.log" 2>&1 ||
    echo "DOSBox failed or timed out"

pass=0 fail=0
for n in $names; do
    ok=1
    for d in HOST DOS; do
        for x in SCR INI LOG; do
            w=$work/$d/$n.$x
            case $x in
            SCR) want=$here/$n.scr
                 if [ $d = DOS ] && [ -f "$here/$n.dos" ]; then
                     [ $record = 0 ] || tr -d '\r' < "$w" > "$here/$n.dos"
                     want=$here/$n.dos
                 fi ;;
            INI) want=$here/$n.ino ;;
            LOG) want=/dev/null ;;
            esac
            [ -e "$want" ] || [ $x != INI ] || continue
            tr -d '\r' < "$w" > "$w.txt" 2>/dev/null || : > "$w.txt"
            diff "$want" "$w.txt" > "$work/diff" ||
                { echo "FAIL $n: another $n.$x ($d)"; head -20 "$work/diff"; ok=0; }
        done
    done
    if [ $ok = 1 ]; then pass=$((pass + 1)); else fail=1; fi
done
# in a terminal of Linux
if [ -z "${B16_ONLY:-}" ] && [ "${B16_SHARD%/*}" = 0 ] && command -v python3 > /dev/null; then
    timeout 30 python3 "$here/term.py" "$host/ide16" > "$work/term" 2>&1 ||
        echo "(failed or timed out)" >> "$work/term"
    [ $record = 0 ] || cp "$work/term" "$here/term.scr"
    if diff "$here/term.scr" "$work/term" > "$work/diff"; then
        pass=$((pass + 1))
    else
        echo "FAIL term.py: other screens"; head -20 "$work/diff"; fail=1
    fi
fi
echo "IDE: $pass passed"
exit $fail
