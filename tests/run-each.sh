#!/bin/bash
# Usage: bash tests/run-each.sh <build folder> [seconds for a program] [seconds for one test]
# Runs each test program whole, which on Windows is much faster than ctest. If one does not get to its end, its tests
# run one by one, to name all that hang or crash.
build=$1
seconds=${2:-300}
seconds_for_one=${3:-60}
failed=0

report() {
    failed=1
    echo "::error::$1"
}

for program in $(find "$build" -name 'pongocad*tests.exe' -not -path '*/CMakeFiles/*'); do
    name=$(basename "$program" .exe)
    echo "== $name"
    timeout "$seconds" "$program" > "$name.log" 2>&1 < /dev/null
    if grep -q "^All tests passed" "$name.log"; then
        grep "^All tests passed" "$name.log"
        continue
    fi
    if grep -q "^test cases:" "$name.log"; then
        cat "$name.log"
        while read -r line; do report "$name: $line"; done < <(grep -A 1 "FAILED:" "$name.log" | grep -v "^--" | head -n 8)
        failed=1
        continue
    fi
    tail -n 20 "$name.log"
    report "$name does not get to its end. Its tests run one by one."
    while IFS= read -r test; do
        pattern=$(printf '%s' "$test" | sed 's/[][,\\"*~]/\\&/g')
        timeout "$seconds_for_one" "$program" "$pattern" > one.log 2>&1 < /dev/null
        code=$?
        if [ $code = 124 ]; then
            report "$name: \"$test\" hangs"
        elif [ $code != 0 ] && [ $code != 4 ]; then # 4: skipped
            cat one.log
            report "$name: \"$test\" ends with code $code: $(grep -A 1 "FAILED:" one.log | tail -n 1)"
        fi
    done < <("$program" --list-tests --verbosity quiet < /dev/null | tr -d '\r')
done
exit $failed
