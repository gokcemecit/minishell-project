#!/bin/bash

echo "===== Mini Shell Tests ====="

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


echo "===== Test Results ====="
echo "Passed: $passed"
echo "Failed: $failed"

if ["$failed" -gt 0 ]; then
    exit 1
fi 

exit 0
