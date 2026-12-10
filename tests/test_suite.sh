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


# Test 8: hard link

echo "hello link" > "$TEST_DIR/a.txt"

run_shell "mylink $TEST_DIR/a.txt $TEST_DIR/b.txt" > /dev/null

inode_a=$(stat -c %i "$TEST_DIR/a.txt")
inode_b=$(stat -c %i "$TEST_DIR/b.txt")
links_a=$(stat -c %h "$TEST_DIR/a.txt")

# a hard link has the same inode and the link count becomes 2
if [ "$inode_a" = "$inode_b" ] && [ "$links_a" -eq 2 ]; then
    pass "Hard link: same inode and link count 2"
else
    fail "Hard link: same inode and link count 2"
fi

# Test 9: symbolic link and readlink

run_shell "mysymlink $TEST_DIR/a.txt $TEST_DIR/s.txt" "myreadlink $TEST_DIR/s.txt" > "$TEST_DIR/readlink.txt"

if [ -L "$TEST_DIR/s.txt" ] && grep -q "$TEST_DIR/a.txt" "$TEST_DIR/readlink.txt"; then
    pass "Symbolic link: myreadlink prints the target"
else
    fail "Symbolic link: myreadlink prints the target"
fi

# Test 10: chmod

run_shell "mychmod 640 $TEST_DIR/a.txt" > /dev/null

mode=$(stat -c %a "$TEST_DIR/a.txt")

if [ "$mode" = "640" ]; then
    pass "mychmod: file mode is 640"
else
    fail "mychmod: file mode is 640"
fi

# Test 11: umask

run_shell 'myumask 077' "echo hi > $TEST_DIR/masked.txt" \
          'myumask 022' "echo hi > $TEST_DIR/unmasked.txt" > /dev/null

masked=$(stat -c %a "$TEST_DIR/masked.txt")
unmasked=$(stat -c %a "$TEST_DIR/unmasked.txt")

# 0666 without the 077 mask is 600, without the 022 mask is 644
if [ "$masked" = "600" ] && [ "$unmasked" = "644" ]; then
    pass "myumask: new files get mode 600 and 644"
else
    fail "myumask: new files get mode 600 and 644"
fi

# Test 12: open, unlink and read

echo "still readable after unlink" > "$TEST_DIR/u.txt"

# open the file before unlinking it, fd 3 stays open
exec 3< "$TEST_DIR/u.txt"

run_shell "myunlink $TEST_DIR/u.txt" > /dev/null

# the name is gone from the directory, but fd 3 can still read the data
if [ ! -e "$TEST_DIR/u.txt" ] && cat <&3 | grep -q 'still readable after unlink'; then
    pass "Open-unlink-read: open fd still reads after myunlink"
else
    fail "Open-unlink-read: open fd still reads after myunlink"
fi

exec 3<&-


# Test 13: benchmark, three-run time means for the E4 table

# 20 MiB source file in the temp directory
dd if=/dev/urandom of="$TEST_DIR/bench_src.bin" bs=1M count=20 status=none

bench_ok=1

echo
echo "===== E4 Copy Performance (20 MiB source, time in seconds) ====="
printf '%-24s %8s %8s %8s %8s %8s %8s\n' \
       "Method / Buffer" "Run 1" "Run 2" "Run 3" "Mean" "User" "System"

# method and buffer size pairs from the recommended E4 table, plus method C
for bench_case in "A 1" "B 128" "B 1024" "B 8192" "B 65536" \
                  "C 1" "D 128" "D 1024" "D 8192" "D 65536"; do
    set -- $bench_case
    method=$1
    bufsize=$2
    target="$TEST_DIR/bench_out_${method}.bin"
    bench_cmd="mycat_bench $method $bufsize $TEST_DIR/bench_src.bin $target"

    real_sum=0
    user_sum=0
    sys_sum=0
    runs=""

    for run in 1 2 3; do
        # the time command writes "real user sys" to the time file
        if [ -x /usr/bin/time ]; then
            /usr/bin/time -f '%e %U %S' -o "$TEST_DIR/time.txt" \
                sh -c "printf '%s\nexit\n' '$bench_cmd' | '$SHELL_BIN'" > /dev/null 2>&1
        else
            # fallback when /usr/bin/time is not installed: bash builtin time
            TIMEFORMAT='%R %U %S'
            { time sh -c "printf '%s\nexit\n' '$bench_cmd' | '$SHELL_BIN'" > /dev/null 2>&1 ; } \
                2> "$TEST_DIR/time.txt"
        fi

        read real user sys < "$TEST_DIR/time.txt"

        # every copy must have the same size and content as the source
        if ! cmp -s "$TEST_DIR/bench_src.bin" "$target"; then
            bench_ok=0
        fi

        runs="$runs $real"
        real_sum=$(awk -v a="$real_sum" -v b="$real" 'BEGIN { printf "%.2f", a + b }')
        user_sum=$(awk -v a="$user_sum" -v b="$user" 'BEGIN { printf "%.2f", a + b }')
        sys_sum=$(awk -v a="$sys_sum" -v b="$sys" 'BEGIN { printf "%.2f", a + b }')
    done

    mean=$(awk -v a="$real_sum" 'BEGIN { printf "%.2f", a / 3 }')
    user_mean=$(awk -v a="$user_sum" 'BEGIN { printf "%.2f", a / 3 }')
    sys_mean=$(awk -v a="$sys_sum" 'BEGIN { printf "%.2f", a / 3 }')

    case $bufsize in
        1)     label="1 byte" ;;
        128)   label="128 B" ;;
        1024)  label="1 KiB" ;;
        8192)  label="8 KiB" ;;
        65536) label="64 KiB" ;;
    esac

    case $method in
        A) name="read/write" ;;
        B) name="read/write" ;;
        C) name="fgetc/fputc" ;;
        D) name="fread/fwrite" ;;
    esac

    printf '%-24s %8s %8s %8s %8s %8s %8s\n' \
           "$method $name - $label" $runs "$mean" "$user_mean" "$sys_mean"
done

echo

# scenario 10: all benchmark copies are identical to the source
if [ "$bench_ok" -eq 1 ]; then
    pass "Benchmark: all copies match the 20 MiB source"
else
    fail "Benchmark: all copies match the 20 MiB source"
fi


echo "===== Test Results ====="
echo "Passed: $passed"
echo "Failed: $failed"

if [ "$failed" -gt 0 ]; then
    exit 1
fi 

exit 0
