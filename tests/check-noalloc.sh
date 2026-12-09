#!/bin/bash
# SPEC section 8: nothing is allocated per file. dos_packet and dos_setdate (the shared dos13.c, called
# once per copied file and per drawer) must not call AllocMem: they use one static packet, reply port
# and name buffer. This scans exactly that region of src/dos13.c, comments removed first.
# The emulator test T19a counts the AllocMem calls of a real run; this is the cheap host half.
#   check-noalloc.sh [--selftest]
set -uo pipefail
cd "$(dirname "$0")/.."
region() {   # file -> the code between the "packets" and "paths" section markers, without comments
  sed -n '/^\/\* ---- packets/,/^\/\* ---- paths/p' "$1" | gcc -fpreprocessed -dD -E -x c - 2>/dev/null
}
bad() { grep -n -w -E 'AllocMem|AllocVec|AllocAbs|AllocEntry' ; }
if [ "${1:-}" = "--selftest" ]; then
  t=$(mktemp -d)
  printf '/* ---- packets */
void f(void){ AllocMem(1,0); }
/* ---- paths */
' > "$t/bad.c"
  printf '/* ---- packets */
void f(void){ /* AllocMem here is a comment */ }
/* ---- paths */
' > "$t/ok.c"
  region "$t/bad.c" | bad > /dev/null; r1=$?
  region "$t/ok.c" | bad > /dev/null; r2=$?
  rm -rf "$t"
  if [ $r1 = 0 ] && [ $r2 = 1 ]; then echo "PASS selftest: planted AllocMem found, comment ignored"; exit 0; fi
  echo "FAIL selftest (bad=$r1 ok=$r2)"; exit 1
fi
n=$(region src/dos13.c | wc -l)
[ "$n" -gt 10 ] || { echo "FAIL could not find the packets section of src/dos13.c"; exit 1; }
if region src/dos13.c | bad; then echo "FAIL dos_packet/dos_setdate allocate memory (lines above): SPEC section 8"; exit 1; fi
echo "PASS dos_packet and dos_setdate allocate nothing (static packet, port and name buffer)"
