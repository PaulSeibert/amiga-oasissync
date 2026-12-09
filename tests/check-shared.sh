#!/bin/bash
# Shared-code check (SPEC section 7): util, dos13 and match come from Oasis (same author,
# ~/amiga-sw/oasis, github.com/PaulSeibert/amiga-oasis). Two checks per file:
#   1. every copy equals the checksum recorded in tests/shared.sha256 (nobody edited a copy here)
#   2. if an Oasis checkout is present ($OASIS_SRC, default ~/amiga-sw/oasis/src) every copy still
#      equals Oasis's file (Oasis changed: copy the new file, rebuild, update shared.sha256)
# A line ending in "patched" marks the one documented divergence (SPEC section 7): the copy is Oasis's
# file plus the unified diff in docs/OASIS-PATCH.md. For such a file check 2 applies that diff to
# Oasis's file and compares the result with our copy, so the patch Oasis 1.1 is asked to take is
# exactly the difference, no more and no less.
set -uo pipefail
cd "$(dirname "$0")/.."
OASIS_SRC=${OASIS_SRC:-$HOME/amiga-sw/oasis/src}
rc=0
if [ ! -f tests/shared.sha256 ]; then echo "FAIL tests/shared.sha256 is missing"; exit 1; fi
n=0
while read -r sum file flag; do
  case "$sum" in ''|'#'*) continue ;; esac
  n=$((n + 1))
  if [ ! -f "src/$file" ]; then echo "FAIL src/$file is missing"; rc=1; continue; fi
  have=$(sha256sum "src/$file" | cut -d' ' -f1)
  if [ "$have" = "$sum" ]; then echo "PASS src/$file matches the recorded checksum"
  else echo "FAIL src/$file was changed here (recorded $sum, have $have)"; rc=1; fi
  if [ ! -f "$OASIS_SRC/$file" ]; then echo "INFO no Oasis checkout at $OASIS_SRC: drift check skipped for $file"; continue; fi
  if [ "$flag" = patched ]; then
    t=$(mktemp -d)
    mkdir -p "$t/src"
    cp "$OASIS_SRC/$file" "$t/src/$file"
    awk '/^```diff$/{on=1;next} /^```/{on=0} on' docs/OASIS-PATCH.md > "$t/patch.diff"
    awk '/^```diffmark$/{on=1;next} /^```/{on=0} on' docs/OASIS-PATCH.md > "$t/mark.diff"
    if [ ! -s "$t/patch.diff" ]; then echo "FAIL docs/OASIS-PATCH.md has no diff block"; rc=1
    elif ! (cd "$t" && patch -s -p1 < patch.diff && { [ ! -s mark.diff ] || patch -s -p1 < mark.diff; }); then echo "FAIL the patch in docs/OASIS-PATCH.md does not apply to Oasis's $file"; rc=1
    elif [ "$(sha256sum "$t/src/$file" | cut -d' ' -f1)" = "$have" ]; then echo "PASS src/$file equals Oasis's $file plus docs/OASIS-PATCH.md"
    else echo "FAIL src/$file differs from Oasis's $file plus the documented patch"; rc=1; fi
    rm -rf "$t"
  else
    live=$(sha256sum "$OASIS_SRC/$file" | cut -d' ' -f1)
    if [ "$live" = "$have" ]; then echo "PASS src/$file equals Oasis's $file"
    else echo "FAIL src/$file differs from Oasis's file: Oasis changed, re-copy and update shared.sha256"; rc=1; fi
  fi
done < tests/shared.sha256
[ "$n" -gt 0 ] || { echo "FAIL shared.sha256 lists no files"; rc=1; }
[ $rc = 0 ] && echo "SHARED CHECK PASSED" || echo "SHARED CHECK FAILED"
exit $rc
