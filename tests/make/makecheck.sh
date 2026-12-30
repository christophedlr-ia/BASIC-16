#!/bin/sh
# MAKE16: the scripts NAME.mk give the messages NAME.out and the outputs of
# the programs NAME.res, on the host and under DOS (only DOS runs the
# programs); and each program of tests/cg gets the same .EXE as from BC16
# and LINK16 called by hand.
#
#   tests/make/makecheck.sh [-r]
#
# Commands of a script: make ARGUMENTS, copy FROM TO, run PROGRAM. Each
# script works in its own copy of files/. -r records (read the results).
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
host=$root/build/host
record=0
[ "${1:-}" = -r ] && record=1
work=$(mktemp -d "${TMPDIR:-/tmp}/b16make.XXXXXX")
[ "${B16_KEEP:-0}" = 1 ] && echo "work directory: $work" || \
    trap 'rm -rf "$work"' EXIT
mkdir "$work/H" "$work/D"
export LIB="$root/build/rt"
# the DOS tools, with the runtime beside them
mkdir "$work/T"
cp "$root/build/dos/BC16.EXE" "$root/build/dos/LINK16.EXE" \
    "$root/build/dos/MAKE16.EXE" "$root/build/rt/B16RT.LIB" "$work/T/"
printf '@ECHO OFF\r\n' > "$work/D/RUN.BAT"
for f in "$here"/*.mk; do
    n=$(basename "$f" .mk)
    cp -r "$here/files" "$work/H/$n"
    cp -r "$here/files" "$work/D/$n"
    printf 'CD %s\r\n' "$n" >> "$work/D/RUN.BAT"
    k=0
    while read -r cmd args; do
        case $cmd in
        make)
            k=$((k + 1))
            echo "== make $args" >> "$work/H/$n.OUT"
            (cd "$work/H/$n" && "$host/make16" -NOLOGO \
                $(echo " $args" | sed 's# /# -#g') >> "../$n.OUT" 2>&1) || :
            printf 'ECHO == make %s >> ..\\%s.OUT\r\n' "$args" "$n" >> "$work/D/RUN.BAT"
            printf 'E:\\MAKE16 /NOLOGO %s >> ..\\%s.OUT\r\n' "$args" "$n" >> "$work/D/RUN.BAT" ;;
        copy)
            (cd "$work/H/$n" && cp $args)
            printf 'COPY %s > NUL\r\n' "$args" >> "$work/D/RUN.BAT" ;;
        run)
            printf 'ECHO == %s >> ..\\%s.RES\r\nIF EXIST %s.EXE %s.EXE >> ..\\%s.RES\r\n' \
                "$args" "$n" "$args" "$args" "$n" >> "$work/D/RUN.BAT" ;;
        esac
    done < "$f"
    printf 'CD ..\r\n' >> "$work/D/RUN.BAT"
done
printf 'EXIT\r\n' >> "$work/D/RUN.BAT"
# (DOSBox SVN's dynamic core crashes when a 32-bit program has run five others)
sed 's/^core=.*/core=normal/' "$root/tests/dos/dosbox.conf" > "$work/dosbox.conf"
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 100 \
    dosbox -conf "$work/dosbox.conf" -c "mount c \"$work/D\"" \
    -c "mount e \"$work/T\"" -c "c:" -c "RUN.BAT" > "$work/dosbox.log" 2>&1 ||
    echo "DOSBox failed or timed out"

pass=0 fail=0
# one way of writing switches, directories and the library's place
plain() {
    tr -d '\r' < "$1" | sed 's/ *$//
        s#E:\\B16RT#B16RT#; s#\\#/#g; s# -\([A-Z]\)# /\1#g'
}
for f in "$here"/*.mk; do
    n=$(basename "$f" .mk) ok=1
    [ $record = 0 ] || { plain "$work/H/$n.OUT" > "$here/$n.out"
                         plain "$work/D/$n.RES" > "$here/$n.res"; }
    for x in H/$n.OUT D/$n.OUT D/$n.RES; do
        case $x in *.OUT) want=$n.out ;; *) want=$n.res ;; esac
        plain "$work/$x" > "$work/plain"
        diff "$here/$want" "$work/plain" > "$work/diff" ||
            { echo "FAIL $n: $x"; head -30 "$work/diff"; ok=0; }
    done
    if [ $ok = 1 ]; then pass=$((pass + 1)); else fail=1; fi
done

# the programs of tests/cg
same=0
mkdir "$work/C"
cd "$work/C"
for f in "$root"/tests/cg/*.BAS; do
    n=$(basename "$f" .BAS)
    opt=
    [ ! -f "${f%.BAS}.opt" ] || opt=$(tr -d '\r\n' < "${f%.BAS}.opt")
    case " $opt " in *" -FS "*) continue ;; esac
    cp "$f" .
    for i in "$root"/tests/cg/*.BI; do [ ! -f "$i" ] || cp "$i" .; done
    "$host/bc16" $opt "$n.BAS" > /dev/null 2>&1 || :
    # (a program of two modules does not link alone)
    "$host/link16" -NOLOGO -BATCH -NOD "$n,,NUL,B16RT;" > /dev/null 2>&1 || continue
    mv "$n.EXE" WANT.EXE
    echo "compile = $opt" > OPT.PRJ
    "$host/make16" -A -O:OPT.PRJ "$n.BAS" > LOG 2>&1 || :
    if cmp -s "$n.EXE" WANT.EXE; then
        same=$((same + 1))
    else
        echo "FAIL $n: another .EXE than by hand"; tail -3 LOG; fail=1
    fi
done
[ $same -gt 80 ] || { echo "FAIL: only $same programs compared"; fail=1; }
echo "projects: $pass scripts passed, $same programs as by hand"
exit $fail
