#!/bin/bash
# Host tests (no emulator): compile and run what can run on the PC. Exit status 1 if any fails.
#   decide    table-driven tests of the pure decision function (tests/test_decide.c)
#   shared    util/dos13/match are unchanged copies of Oasis's files (tests/check-shared.sh)
#   errors    T21: ERROR_* values in src/errtab.c equal the toolchain's dos/dos.h (needs docker)
#   banned    no V36+ call anywhere in src/ (tests/check-banned.sh), plus its self-test
set -uo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
rc=0
echo "== decide"
if gcc -Wall -Wextra -Isrc -o build/test_decide tests/test_decide.c src/decide.c && build/test_decide; then :; else rc=1; fi
echo "== shared"
tests/check-shared.sh || rc=1
echo "== errors (T21)"
python3 tests/check-errors.py && python3 tests/check-errors.py --selftest || rc=1
echo "== banned calls"
tests/check-banned.sh --selftest && tests/check-banned.sh || rc=1
[ $rc = 0 ] && echo "HOST TESTS PASSED" || echo "HOST TESTS FAILED"
exit $rc
