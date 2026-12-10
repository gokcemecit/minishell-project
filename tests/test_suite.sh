#!/bin/bash

echo "===== Mini Shell Tests ====="

SHELL_BIN="$(cd "$(dirname "$0")/.." && pwd)/minishell"

if [ ! -x "$SHELL_BIN" ]; then
    echo "Build minishell first using make"
    exit 1
fi

TEST_DIR=$(mktemp -d) || exit 1

trap 'rm -rf "$TEST_DIR"' EXIT

passed=0
failed=0

pass () {
    echo "PASS: $1"
    passed=$((passed + 1))
}

fail (){
    echo "FAIL: $1"
    failed=$((failed + 1))
}

run_shell(){
    printf '%s\n' "$@" exit | "$SHELL_BIN"
}

# Test 1 : external command and waiting

start=$(date +%s%N)

run_shell 'sleep 2' 'echo external_ok' > result.txt

end=$(date +%s%N)
elapsed=$((end - start))

if grep -q 'external_ok' result.txt && [ "$elapsed" -ge 2000000000 ]; then
    pass "External command and waiting"
else 
    fail "External command and waiting"
fi

# Test 2 : output and append redirection

run_shell 'echo old > output.txt' \ 'echo hello > output.txt' \ 'echo world >> output.txt' > /dev/null

printf 'hello\nworld\n' > expected.txt

if cmp -s output.txt expected.txt ; then
    pass "Output and append redirection"
else
    fail "Output and append redirection"
fi

# Test 3 : input redirection

echo 'input_test' > input.txt

run_shell 'cat < input.txt > result.txt' >/dev/null

if cmp -s input.txt result.txt; then
    pass "Input redirection"
else
    fail "Input redirection"
fi

# Test 4 : error redirection

run_shell 'ls nonexistent.txt 2> error.txt' > terminal.txt 2> terminal_error.txt

if [ -s error.txt ] && [ ! -s terminal_error.txt ]; then
    pass "Error redirection"
else
    fail "Error redirection"
fi

# Test 5: redirection order

run_shell "sh -c 'echo normal; echo error >&2' > both.txt 2>&1" \ > terminal.txt 2> terminal_error.txt

printf 'normal\nerror\n' > expected.txt

if cmp -s both.txt expected.txt && [ ! -s terminal_error.txt ]; then
    pass "Redirection order: > file 2>&1"
else
    fail "Redirection order: > file 2>&1"
fi

run_shell "sh -c 'echo normal; echo error >&2' 2>&1 > only.txt" \ > terminal.txt 2> terminal_error.txt

echo "normal" > expected.txt

if cmp -s only.txt expected.txt && grep -q 'error' terminal.txt && [ ! -s terminal_error.txt ]; then
    pass "Redirection order: 2>&1 > file"
else
    fail "Redirection order: 2>&1 > file"
fi

# Test 6: arbitrary file descriptor

run_shell "sh -c 'echo fd_test >&3' 3> fd3.txt" \ > /dev/null

echo "fd_test" > expected.txt

if cmp -s fd3.txt expected.txt; then
    pass "Arbitrary file descriptor"
else
    fail "Arbitrary file descriptor"
fi

# Test 7: invalid syntax and recovery

run_shell 'echo hello >' \ 'echo hello 2>&' \ 'echo still_working' \ > terminal.txt 2> errors.txt

if grep -q 'Missing redirection filename' errors.txt &&
   grep -q 'Missing source fd' errors.txt &&
   grep -q 'still_working' terminal.txt; then
    pass "Invalid syntax and shell recovery"
else
    fail "Invalid syntax and shell recovery"
fi


echo "===== Test Results ====="
echo "Passed: $passed"
echo "Failed: $failed"

if [ "$failed" -gt 0 ]; then
    exit 1
fi 

exit 0
