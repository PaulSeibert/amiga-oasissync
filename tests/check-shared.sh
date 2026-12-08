#!/bin/bash
# Shared-code check (SPEC section 7): util, dos13 and match are copied unchanged from Oasis (same
# author, ~/amiga-sw/oasis, github.com/PaulSeibert/amiga-oasis). Two checks:
#   1. every copy equals the checksum recorded in tests/shared.sha256 (nobody edited a copy here)
#   2. if an Oasis checkout is present ($OASIS_SRC, default ~/amiga-sw/oasis/src) every copy still
#      equals Oasis's file (Oasis changed: copy the new file, rebuild, update shared.sha256)
set -uo pipefail
cd "$(dirname "$0")/.."
OASIS_SRC=${OASIS_SRC:-$HOME/amiga-sw/oasis/src}
rc=0
if [ ! -f tests/shared.sha256 ]; then echo "FAIL tests/shared.sha256 is missing"; exit 1; fi
n=0
while read -r sum file; do
  case "$sum" in ''|'#'*) continue ;; esac
  n=$((n + 1))
  if [ ! -f "src/$file" ]; then echo "FAIL src/$file is missing"; rc=1; continue; fi
  have=$(sha256sum "src/$file" | cut -d' ' -f1)
  if [ "$have" = "$sum" ]; then echo "PASS src/$file matches the recorded checksum"
  else echo "FAIL src/$file was changed here (recorded $sum, have $have)"; rc=1; fi
  if [ -f "$OASIS_SRC/$file" ]; then
    live=$(sha256sum "$OASIS_SRC/$file" | cut -d' ' -f1)
    if [ "$live" = "$have" ]; then echo "PASS src/$file equals Oasis's $file"
    else echo "FAIL src/$file differs from Oasis's file: Oasis changed, re-copy and update shared.sha256"; rc=1; fi
  else echo "INFO no Oasis checkout at $OASIS_SRC: drift check skipped for $file"; fi
done < tests/shared.sha256
[ "$n" -gt 0 ] || { echo "FAIL shared.sha256 lists no files"; rc=1; }
[ $rc = 0 ] && echo "SHARED CHECK PASSED" || echo "SHARED CHECK FAILED"
exit $rc
