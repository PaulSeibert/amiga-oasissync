#!/bin/bash
# Host tests (no emulator): compile and run what can run on the PC. Exit status 1 if any fails.
#   decide    table-driven tests of the pure decision function (tests/test_decide.c)
#   shared    util/dos13/match are unchanged copies of Oasis's files (tests/check-shared.sh)
#   errors    T21: ERROR_* values in src/errtab.c equal the toolchain's dos/dos.h (needs docker)
#   banned    no V36+ call anywhere in src/ (tests/check-banned.sh), plus its self-test
#   noalloc   dos_packet/dos_setdate allocate nothing per file (tests/check-noalloc.sh, SPEC section 8)
#   prune     the MAXPRUNE brake (tests/test_prune.c)
#   errmap    error number -> action table of SPEC section 4 (tests/test_errmap.c)
#   prefs     the S:OasisSync.prefs parser, T15 (tests/test_prefs.c) and the shipped example file
#   snap      the snapshot's names, dating, inside-the-target test, LhA command line (tests/test_snap.c)
#   leak      the T19 ten-round AvailMem rule can go red (tools/checkdaemon.py --selftest)
#   proto     IPC validation, command words and schedule arithmetic, T16 T18 (tests/test_proto.c)
set -uo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
rc=0
echo "== decide"
if gcc -Wall -Wextra -Isrc -o build/test_decide tests/test_decide.c src/decide.c && build/test_decide; then :; else rc=1; fi
echo "== prune brake"
if gcc -Wall -Wextra -Isrc -o build/test_prune tests/test_prune.c src/decide.c && build/test_prune; then :; else rc=1; fi
echo "== error mapping"
if gcc -Wall -Wextra -Isrc -o build/test_errmap tests/test_errmap.c src/errtab.c && build/test_errmap; then :; else rc=1; fi
echo "== prefs parser (T15)"
if gcc -Wall -Wextra -Isrc -o build/test_prefs tests/test_prefs.c src/prefs.c src/sched.c src/snapname.c && build/test_prefs examples/OasisSync.prefs; then :; else rc=1; fi
echo "== snapshot names, dating, command line (T22 host part)"
if gcc -Wall -Wextra -Isrc -o build/test_snap tests/test_snap.c src/snapname.c && build/test_snap; then :; else rc=1; fi
echo "== IPC validation and schedule (T16, T18)"
if gcc -Wall -Wextra -Isrc -o build/test_proto tests/test_proto.c src/proto.c src/sched.c && build/test_proto; then :; else rc=1; fi
echo "== no allocation per file"
tests/check-noalloc.sh --selftest && tests/check-noalloc.sh || rc=1
echo "== shared"
tests/check-shared.sh || rc=1
echo "== errors (T21)"
python3 tests/check-errors.py && python3 tests/check-errors.py --selftest || rc=1
echo "== leak rule selftest (T19 over N rounds)"
python3 tools/checkdaemon.py --selftest || rc=1
echo "== banned calls"
tests/check-banned.sh --selftest && tests/check-banned.sh || rc=1
[ $rc = 0 ] && echo "HOST TESTS PASSED" || echo "HOST TESTS FAILED"
exit $rc
