#!/bin/bash
# Tests for Planet Shield. Usage: bash test.sh
pass=0; fail=0
check() {   # check "name" "what we got" "what we want"
    if [ "$2" = "$3" ]; then echo "PASS  $1"; pass=$((pass+1))
    else echo "FAIL  $1 (got '$2', wanted '$3')"; fail=$((fail+1)); fi
}
results() { ./program "$@" | grep -E '^(Hits|Shield)'; }
counts()  { ./program "$@" | awk '/Thread [0-9]+:/ {printf "%s ", $3}'; }

echo "--- 1. Build without warnings"
check "gcc prints no warnings" \
      "$(gcc -Wall -Wextra -pthread -o program program.c -lm 2>&1)" ""

echo "--- 2. Same correct result with 1, 2, 4 and 8 threads"
for n in 10 1003 200000; do
    one=$(results $n 1)                       # 1 thread = no race possible
    for t in 1 2 4 8; do
        ./program $n $t lock > /dev/null
        check "$n meteors, $t threads: result is CORRECT" "$?" 0
        check "$n meteors, $t threads: same as 1 thread" "$(results $n $t)" "$one"
    done
done

echo "--- 3. Fair workload division"
check "10 meteors on 3 threads" "$(counts 10 3)" "4 3 3 "
check "12 meteors on 4 threads" "$(counts 12 4)" "3 3 3 3 "
check "3 meteors on 5 threads"  "$(counts 3 5)"  "1 1 1 0 0 "

echo "--- 4. Wrong input is rejected"
for args in "" "100" "0 4" "100 0" "-5 2" "abc 4" "100 4x" "100 4 maybe"; do
    ./program $args > /dev/null 2>&1
    check "rejected: '$args'" "$?" 2
done

echo "--- 5. Race condition demo (mutex OFF)"
wrong=0
for i in 1 2 3 4 5; do
    ./program 1000000 4 nolock > /dev/null || wrong=$((wrong+1))
done
echo "INFO  wrong result in $wrong of 5 runs without the mutex"
echo "      (a race depends on timing, so this is not counted as pass or fail)"

echo; echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
