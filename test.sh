#!/bin/bash
# Simple tests for the planets program
pass=0; fail=0
check() { if [ "$2" = "$3" ]; then echo "PASS  $1"; pass=$((pass+1))
          else echo "FAIL  $1 (got '$2', wanted '$3')"; fail=$((fail+1)); fi; }

good=0
for i in $(seq 20); do ./planets 100000 safe > /dev/null && good=$((good+1)); done
check "safe mode is correct in 20 of 20 runs" "$good" 20

check "all 8 planets receive a message" "$(./planets 1000 | grep -c 'received >')" 8
check "Earth's message comes from Venus" "$(./planets 1000 | grep -c '^Earth .*I am Venus')" 1
check "Earth is back at 0 degrees after 365 days" \
      "$(./planets 365 | grep -cE 'I am Earth at (0|360) degrees')" 1

./planets 0 > /dev/null 2>&1; check "0 days is rejected" "$?" 2
./planets abc > /dev/null 2>&1; check "text instead of days is rejected" "$?" 2

bad=0
for i in $(seq 20); do ./planets 100000 unsafe > /dev/null || bad=$((bad+1)); done
check "unsafe mode shows the race in at least 1 of 20 runs" "$([ $bad -gt 0 ] && echo yes)" yes
echo "      (the race appeared in $bad of 20 runs)"

echo; echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
