#!/bin/bash
# Host tests (no emulator): compile and run what can run on the PC. Exit status 1 if any fails.
#   decide    table-driven tests of the pure decision function (tests/test_decide.c)
set -uo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
rc=0
echo "== decide"
if gcc -Wall -Wextra -Isrc -o build/test_decide tests/test_decide.c src/decide.c && build/test_decide; then :; else rc=1; fi
[ $rc = 0 ] && echo "HOST TESTS PASSED" || echo "HOST TESTS FAILED"
exit $rc
