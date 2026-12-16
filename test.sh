#!/bin/bash
# Tests for the planets program.
#
# What is covered:
#   1. dynamic data      - days come from the command line and from an input file
#   2. workload division - the days are split base + remainder over 1..N threads
#   3. critical section  - safe mode is always correct, unsafe mode shows the race
#   4. argument checking - bad numbers, bad modes, missing files are rejected
#
# Run with:  make test      (or: bash test.sh)
pass=0; fail=0
check() { if [ "$2" = "$3" ]; then echo "PASS  $1"; pass=$((pass+1))
          else echo "FAIL  $1 (got '$2', wanted '$3')"; fail=$((fail+1)); fi; }

P=./planets
if [ ! -x "$P" ]; then echo "Build first: make"; exit 1; fi

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# energy left on the Sun, as printed by the program
energy_left() { $P "$@" | awk '/^Sun energy left:/{print $4}'; }
result()      { $P "$@" | awk '/^Result:/{print $2}'; }
# the number of days each thread got, as printed by the work division table
counts()      { $P "$@" | awk '/^  thread /{printf "%s ", $3}'; }
# "sum of the shares max-min of the shares"
shares()      { counts "$@" | awk '{s=0; mx=-1; mn=1e18; for(i=1;i<=NF;i++){s+=$i; if($i>mx)mx=$i; if($i<mn)mn=$i} print s, mx-mn}'; }
thread_lines() { $P "$@" | grep -c '^  thread '; }

echo "== 1. the data size is dynamic (command line) =="
check "header follows -d"        "$($P -d 777 -t 2 | grep -c 'Days: 777 ')" 1
check "header follows -t"        "$($P -d 777 -t 2 | grep -c 'Threads: 2 ')" 1
check "energy budget follows -d" "$($P -d 200000 -t 4 | grep -c 'Sun energy: 1601000')" 1
check "old style ./planets 1000 safe still works" "$($P 1000 safe | grep -c 'Days: 1000 ')" 1
check "old style ./planets 1000 unsafe sets the mode" "$($P 1000 unsafe | grep -c 'UNSAFE')" 1

echo
echo "== 2. the data size is dynamic (input file) =="
cat > "$tmp/input.txt" <<'EOF'
# how much data, and over how many threads
days    1234
threads 3
mode    safe
EOF
check "days from input file"    "$($P -f "$tmp/input.txt" | grep -c 'Days: 1234 ')" 1
check "threads from input file" "$($P -f "$tmp/input.txt" | grep -c 'Threads: 3 ')" 1
check "input file is correct"   "$(energy_left -f "$tmp/input.txt")" 1000

cat > "$tmp/input2.txt" <<'EOF'
days = 5000
threads = 6
EOF
check "input file accepts 'key = value'" "$($P -f "$tmp/input2.txt" | grep -c 'Threads: 6 .*Days: 5000 ')" 1

check "the sample input.txt in the repo works" \
      "$($P -f input.txt | grep -c 'Threads: 4 .*Days: 200000 ')" 1

echo 4000 > "$tmp/input3.txt"
check "a bare number in the file means days" "$($P -f "$tmp/input3.txt" | grep -c 'Days: 4000 ')" 1

check "the command line wins over the file" "$($P -f "$tmp/input.txt" -d 9000 | grep -c 'Days: 9000 ')" 1
$P -f "$tmp/nope.txt" > /dev/null 2>&1; check "missing input file is rejected" "$?" 2
printf 'days 100\ncolour blue\n' > "$tmp/bad.txt"
$P -f "$tmp/bad.txt" > /dev/null 2>&1; check "unknown setting is rejected" "$?" 2

echo
echo "== 3. workload division: base + remainder =="
check "1000 days over 7 threads: all days given out, spread <= 1" "$(shares -d 1000 -t 7)" "1000 1"
check "1000000 days over 3 threads: all days given out"            "$(shares -d 1000000 -t 3 | awk '{print $1}')" 1000000
check "100000 days over 4 threads: spread is 0"                    "$(shares -d 100000 -t 4 | awk '{print $2}')" 0
check "1 thread gets everything"                                   "$(shares -d 500 -t 1)" "500 0"
check "fewer days than threads still works"                        "$(shares -d 3 -t 8)" "3 1"
check "fewer days than threads: 8 rows in the table"               "$(thread_lines -d 3 -t 8)" 8
check "one row per thread"                                         "$(thread_lines -d 100000 -t 16)" 16

echo
echo "== 4. the critical section protects the Sun =="
good=0
for i in $(seq 20); do [ "$(energy_left -d 100000 -t 4 safe)" = 1000 ] && good=$((good+1)); done
check "safe mode is correct in 20 of 20 runs (4 threads)" "$good" 20

for t in 1 2 3 4 8 16; do
  check "safe mode with $t thread(s) keeps every update" "$(result -d 100000 -t $t safe)" CORRECT
done
check "safe mode with 2 threads and odd data (999 days)" "$(result -d 999 -t 2 safe)" CORRECT
check "safe mode with 8 threads, 1 day each"             "$(result -d 3 -t 8 safe)" CORRECT

echo
echo "== 5. every thread still greets the next one (semaphores) =="
for t in 1 2 4 8; do
  check "all $t thread(s) receive a message" "$($P -d 1000 -t $t | grep -c 'received >')" "$t"
done
check "the last thread writes to thread 0" \
      "$($P -d 1000 -t 4 | grep -c '^thread 0   received > Hello thread 0, I am thread 3')" 1
check "thread 1 gets its message from thread 0" \
      "$($P -d 1000 -t 4 | grep -c '^thread 1   received > Hello thread 1, I am thread 0')" 1

echo
echo "== 6. the race is still visible in unsafe mode =="
bad=0
for i in $(seq 10); do $P -d 1000000 -t 8 unsafe > /dev/null || bad=$((bad+1)); done
check "unsafe mode shows the race in at least 1 of 10 runs" "$([ $bad -gt 0 ] && echo yes)" yes
echo "      (the race appeared in $bad of 10 runs)"
check "unsafe mode with 1 thread cannot race" "$(result -d 1000000 -t 1 unsafe)" CORRECT
check "safe mode on the same heavy data is always correct" "$(result -d 1000000 -t 8 safe)" CORRECT
check "lost updates only ever leave MORE energy on the Sun, never less" \
      "$(for i in 1 2 3; do energy_left -d 1000000 -t 8 unsafe; done | awk '$1<1000{bad=1} END{print bad?"less":"no"}')" no

echo
echo "== 7. bad input is rejected =="
$P -d 0        > /dev/null 2>&1; check "0 days is rejected" "$?" 2
$P -d -5       > /dev/null 2>&1; check "negative days is rejected" "$?" 2
$P -d abc      > /dev/null 2>&1; check "text instead of days is rejected" "$?" 2
$P -d 10000001 > /dev/null 2>&1; check "too many days is rejected" "$?" 2
$P -t 0        > /dev/null 2>&1; check "0 threads is rejected" "$?" 2
$P -t 65       > /dev/null 2>&1; check "too many threads is rejected" "$?" 2
$P -t abc      > /dev/null 2>&1; check "text instead of threads is rejected" "$?" 2
$P -m fast     > /dev/null 2>&1; check "unknown mode is rejected" "$?" 2
$P -d          > /dev/null 2>&1; check "an option without a value is rejected" "$?" 2
$P -x 100      > /dev/null 2>&1; check "unknown option is rejected" "$?" 2
$P -h          > /dev/null 2>&1; check "-h prints the usage and exits 0" "$?" 0

echo
echo "== 8. the orbits are still right =="
check "Earth is back at 0 degrees after 365 days" \
      "$($P -d 365 -t 4 | grep -cE 'Earth=(0|360) ')" 1
check "Mercury is back at 0 degrees after 88 days" \
      "$($P -d 88 -t 2 | grep -cE 'Mercury=(0|360) ')" 1

echo; echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
