#!/bin/bash
# Usage: bash tests/run-each.sh <build folder> [seconds for a program] [seconds for one file of tests]
# Runs each test program whole, which on Windows is much faster than ctest. If one does not get to its end, its tests
# run file by file, to name all that hang or crash.
build=$1
seconds=${2:-300}
seconds_for_file=${3:-120}
failed=0

report() {
    failed=1
    echo "::error::$1"
}

# run <seconds> <name> <program> [tests]: reports what is wrong; fails if the program did not get to its end.
run() {
    local limit=$1 name=$2 code ended last
    shift 2
    SECONDS=0
    # By force: a program with windows may not listen to a polite request.
    timeout -s KILL "$limit" "$@" --durations yes > one.log 2>&1 < /dev/null
    code=$?
    echo "$name: $SECONDS s, code $code"
    if grep -q "^All tests passed\|^test cases:" one.log; then
        if [ $code != 0 ] && [ $code != 4 ]; then # 4: all were skipped
            grep -v "^[0-9.]* s: " one.log
            while read -r line; do report "$name: $line"; done < <(grep -A 3 "FAILED:" one.log | grep -v "^--" | head -n 8)
            failed=1
        fi
        return 0
    fi
    grep -v "^[0-9.]* s: " one.log | tail -n 20
    echo "The slowest that ended:"
    grep "^[0-9.]* s: " one.log | sort -rn | head -n 10
    ended=$(grep -c "^[0-9.]* s: " one.log)
    last=$(grep "^[0-9.]* s: " one.log | tail -n 1 | tr -d '\r')
    words=$(grep "^step: " one.log | tail -n 3 | tr -d '\r' | tr '\n' ' ')
    [ "$SECONDS" -ge "$limit" ] && code="stopped after $limit s"
    report "$name does not get to its end ($code). Parts that ended: $ended, the last: \"$last\" $words"
    return 1
}

for program in $(find "$build" -name 'pongocad*tests.exe' -not -path '*/CMakeFiles/*'); do
    name=$(basename "$program" .exe)
    if ! run "$seconds" "$name" "$program"; then
        files=$(timeout -s KILL 60 "$program" -# --list-tags < /dev/null | grep -o '\[#[^]]*\]')
        [ -z "$files" ] && report "$name does not even start: is a DLL or a plugin of Qt missing?"
        for file in $files; do
            run "$seconds_for_file" "$name $file" "$program" -# "$file"
        done
    fi
done
exit $failed
