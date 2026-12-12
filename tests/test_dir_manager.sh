#!/usr/bin/env bash
set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

TEST_DIR="$(mktemp -d)" || exit 1
trap 'chmod -R u+rwx "$TEST_DIR" 2>/dev/null || true; rm -rf "$TEST_DIR"' EXIT

passed=0
failed=0

pass() {
    echo "PASS: $1"
    passed=$((passed + 1))
}

fail() {
    echo "FAIL: $1"
    if [ "$#" -gt 1 ]; then
        echo "      $2"
    fi
    failed=$((failed + 1))
}

assert_eq() {
    local name="$1"
    local actual="$2"
    local expected="$3"
    if [ "$actual" = "$expected" ]; then
        pass "$name"
    else
        fail "$name" "expected=[$expected] actual=[$actual]"
    fi
}

echo "===== Modül 2 (dir_manager) Test Suite ====="

# Build standalone test driver against src/dir_manager.c with strict warnings
cat > "$TEST_DIR/dir_driver.c" << 'EOF'
#include "dir_manager.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: dir_driver <myls|mydu> [args...]\n");
        return 2;
    }
    if (strcmp(argv[1], "myls") == 0) {
        return myls(argc - 1, argv + 1);
    }
    if (strcmp(argv[1], "mydu") == 0) {
        return mydu(argc - 1, argv + 1);
    }
    fprintf(stderr, "unknown command: %s\n", argv[1]);
    return 2;
}
EOF

DRIVER="$TEST_DIR/dir_driver"
if gcc -Wall -Wextra -Wpedantic -Werror -I"$ROOT_DIR/include" \
    "$TEST_DIR/dir_driver.c" "$ROOT_DIR/src/dir_manager.c" -o "$DRIVER"; then
    pass "Compile dir_manager.c with -Wall -Wextra -Wpedantic -Werror"
else
    fail "Compile dir_manager.c with -Wall -Wextra -Wpedantic -Werror"
    exit 1
fi

# ---------------------------------------------------------------------------
# 1. myls -F file type suffixes, lstat symlink handling, and sorted output
# ---------------------------------------------------------------------------
LS_DIR="$TEST_DIR/ls_case"
mkdir -p "$LS_DIR/z_subdir" "$LS_DIR/a_subdir"
printf 'plain\n' > "$LS_DIR/m_plain.txt"
printf 'hidden\n' > "$LS_DIR/.secret"
printf '#!/bin/sh\necho hi\n' > "$LS_DIR/c_exec.sh"
chmod +x "$LS_DIR/c_exec.sh"
ln -s m_plain.txt "$LS_DIR/b_link_file"
ln -s z_subdir "$LS_DIR/d_link_dir"
ln -s c_exec.sh "$LS_DIR/e_link_exec"
ln -s does_not_exist "$LS_DIR/f_link_broken"

EXPECTED_LS_F=$(printf '%s\n' \
    "a_subdir/" \
    "b_link_file@" \
    "c_exec.sh*" \
    "d_link_dir@" \
    "e_link_exec@" \
    "f_link_broken@" \
    "m_plain.txt" \
    "z_subdir/")

ACTUAL_LS_F=$("$DRIVER" myls -F "$LS_DIR")
RC=$?
assert_eq "myls -F exit status is 0" "$RC" "0"
assert_eq "myls -F sorted suffixes (dir/, symlink@, exec*, plain, skip dotfiles)" \
    "$ACTUAL_LS_F" "$EXPECTED_LS_F"

EXPECTED_LS_PLAIN=$(printf '%s\n' \
    "a_subdir" \
    "b_link_file" \
    "c_exec.sh" \
    "d_link_dir" \
    "e_link_exec" \
    "f_link_broken" \
    "m_plain.txt" \
    "z_subdir")

ACTUAL_LS_PLAIN=$("$DRIVER" myls "$LS_DIR")
assert_eq "myls without -F prints sorted names without suffixes" \
    "$ACTUAL_LS_PLAIN" "$EXPECTED_LS_PLAIN"

mkdir "$TEST_DIR/ls_empty"
ACTUAL_EMPTY=$("$DRIVER" myls -F "$TEST_DIR/ls_empty")
assert_eq "myls -F on empty directory outputs nothing" "$ACTUAL_EMPTY" ""

"$DRIVER" myls -F "$TEST_DIR/nonexistent_dir" >/dev/null 2>&1
if [ "$?" -ne 0 ]; then
    pass "myls -F on nonexistent path returns non-zero"
else
    fail "myls -F on nonexistent path returns non-zero"
fi

"$DRIVER" myls -z "$LS_DIR" >/dev/null 2>&1
if [ "$?" -ne 0 ]; then
    pass "myls rejects invalid option"
else
    fail "myls rejects invalid option"
fi

# ---------------------------------------------------------------------------
# 2. mydu tree walk: . / .. skip, hidden files counted, symlinks not followed
# ---------------------------------------------------------------------------
DU_TREE="$TEST_DIR/du_tree"
mkdir -p "$DU_TREE/sub1/sub2"
dd if=/dev/zero of="$DU_TREE/root.bin" bs=1 count=100 2>/dev/null
dd if=/dev/zero of="$DU_TREE/.hidden.bin" bs=1 count=50 2>/dev/null
dd if=/dev/zero of="$DU_TREE/sub1/a.bin" bs=1 count=200 2>/dev/null
dd if=/dev/zero of="$DU_TREE/sub1/sub2/b.bin" bs=1 count=150 2>/dev/null
ln -s "$DU_TREE" "$DU_TREE/sub1/sub2/loop_root"
ln -s "$DU_TREE/root.bin" "$DU_TREE/link_root_file"

OUT_TREE=$("$DRIVER" mydu "$DU_TREE")
RC=$?
assert_eq "mydu tree walk exit status is 0" "$RC" "0"
BYTES_TREE=$(printf '%s\n' "$OUT_TREE" | awk '{print $1}')
assert_eq "mydu skips . and .., counts hidden files, ignores symlink cycles (500 bytes)" \
    "$BYTES_TREE" "500"

# ---------------------------------------------------------------------------
# 3. mydu vs mydu -n on hard-link trees + KiB/MiB formatting (E3)
# ---------------------------------------------------------------------------
HL_KIB="$TEST_DIR/hl_kib"
mkdir -p "$HL_KIB/d1/d2" "$HL_KIB/d3"
dd if=/dev/zero of="$HL_KIB/orig.bin" bs=1024 count=4 2>/dev/null
ln "$HL_KIB/orig.bin" "$HL_KIB/link1.bin"
ln "$HL_KIB/orig.bin" "$HL_KIB/d1/link2.bin"
ln "$HL_KIB/orig.bin" "$HL_KIB/d1/d2/link3.bin"
ln "$HL_KIB/orig.bin" "$HL_KIB/d3/link4.bin"

OUT_HL_ON=$("$DRIVER" mydu "$HL_KIB")
OUT_HL_OFF=$("$DRIVER" mydu -n "$HL_KIB")
assert_eq "mydu hard-link tracking ON reports 4096 bytes (4.00 KiB)" \
    "$OUT_HL_ON" "$(printf '4096 bytes (4.00 KiB)\t%s' "$HL_KIB")"
assert_eq "mydu -n hard-link tracking OFF reports 20480 bytes (20.00 KiB)" \
    "$OUT_HL_OFF" "$(printf '20480 bytes (20.00 KiB)\t%s' "$HL_KIB")"

HL_MIB="$TEST_DIR/hl_mib"
mkdir -p "$HL_MIB/sub"
dd if=/dev/zero of="$HL_MIB/big.bin" bs=1024 count=1536 2>/dev/null
ln "$HL_MIB/big.bin" "$HL_MIB/sub/big_hl.bin"

OUT_MIB_ON=$("$DRIVER" mydu "$HL_MIB")
OUT_MIB_OFF=$("$DRIVER" mydu -n "$HL_MIB")
assert_eq "mydu MiB formatting with tracking ON (1.50 MiB)" \
    "$OUT_MIB_ON" "$(printf '1572864 bytes (1.50 MiB)\t%s' "$HL_MIB")"
assert_eq "mydu -n MiB formatting with tracking OFF (3.00 MiB)" \
    "$OUT_MIB_OFF" "$(printf '3145728 bytes (3.00 MiB)\t%s' "$HL_MIB")"

# ---------------------------------------------------------------------------
# 4. Bounded DIR* streams under low FD limit + error continuation
# ---------------------------------------------------------------------------
DEEP_DIR="$TEST_DIR/deep"
CUR="$DEEP_DIR"
mkdir -p "$CUR"
for i in $(seq 1 100); do
    CUR="$CUR/d"
    mkdir "$CUR"
    printf '0123456789' > "$CUR/f.txt"
done

OUT_DEEP=$( (ulimit -n 20 && "$DRIVER" mydu "$DEEP_DIR") )
RC=$?
BYTES_DEEP=$(printf '%s\n' "$OUT_DEEP" | awk '{print $1}')
assert_eq "mydu deep tree (depth=100) under ulimit -n 20 succeeds" "$RC" "0"
assert_eq "mydu deep tree byte total is exact (1000 bytes)" "$BYTES_DEEP" "1000"

ERR_DIR="$TEST_DIR/err_continue"
mkdir -p "$ERR_DIR/good_a" "$ERR_DIR/locked" "$ERR_DIR/good_b"
dd if=/dev/zero of="$ERR_DIR/good_a/a.bin" bs=1 count=120 2>/dev/null
dd if=/dev/zero of="$ERR_DIR/locked/secret.bin" bs=1 count=900 2>/dev/null
dd if=/dev/zero of="$ERR_DIR/good_b/b.bin" bs=1 count=180 2>/dev/null
chmod 000 "$ERR_DIR/locked"

OUT_ERR=$("$DRIVER" mydu "$ERR_DIR" 2>"$TEST_DIR/mydu.err")
RC=$?
BYTES_ERR=$(printf '%s\n' "$OUT_ERR" | awk '{print $1}')
if [ "$RC" -ne 0 ] && [ -s "$TEST_DIR/mydu.err" ]; then
    pass "mydu reports unreadable directory to stderr and returns non-zero"
else
    fail "mydu reports unreadable directory to stderr and returns non-zero" "rc=$RC"
fi
assert_eq "mydu continues after permission error and sums readable files (300 bytes)" \
    "$BYTES_ERR" "300"

# ---------------------------------------------------------------------------
# 5. Experiment E3 summary: Hard-link inode tracking ON vs OFF
# ---------------------------------------------------------------------------
echo ""
echo "===== Experiment E3: Hard-Link Inode Tracking ON vs OFF ====="
printf '%-10s %-16s %-16s %-10s\n' "Links" "mydu (bytes)" "mydu -n (bytes)" "Ratio"
for links in 1 2 5 10 50; do
    E3_DIR="$TEST_DIR/e3_$links"
    mkdir -p "$E3_DIR"
    dd if=/dev/zero of="$E3_DIR/base.bin" bs=1024 count=4 2>/dev/null
    if [ "$links" -gt 1 ]; then
        for k in $(seq 2 "$links"); do
            ln "$E3_DIR/base.bin" "$E3_DIR/link_$k.bin"
        done
    fi
    B_ON=$("$DRIVER" mydu "$E3_DIR" | awk '{print $1}')
    B_OFF=$("$DRIVER" mydu -n "$E3_DIR" | awk '{print $1}')
    RATIO=$((B_OFF / B_ON))
    printf '%-10s %-16s %-16s %sx\n' "$links" "$B_ON" "$B_OFF" "$RATIO"
    assert_eq "E3 ($links links): mydu=4096 and mydu -n=$((4096 * links))" \
        "${B_ON}:${B_OFF}" "4096:$((4096 * links))"
done

echo ""
echo "===== Test Results ====="
echo "Passed: $passed"
echo "Failed: $failed"

if [ "$failed" -gt 0 ]; then
    exit 1
fi

exit 0
