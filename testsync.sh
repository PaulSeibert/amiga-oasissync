#!/bin/bash
# OasisSync emulator test (SPEC section 11): builds the program, makes the fixture in the emulator's
# Work: folder, builds a boot disk whose startup-sequence runs "oasissync RUN" for each test, runs
# WinUAE (under the shared emulator lock) and checks the result trees on the PC with checksync.py.
#
#   ./testsync.sh ks13|ks31 [--suite m0|full] [--no-run]
#
#   --suite m0     only T01, one round (the M0 harness proof)
#   --suite perf   throughput: OasisSync RUN against Oasis's own COPY (tools/checkperf.py)
#   --suite t19    the AvailMem bisection of T19 (tools/checkt19.py): one stage at a time, two rounds
#   --suite t19full  the full M1 sequence with an AvailMem dump after every single command
#   --suite full   T01 T02 T03 T05 T06 T10, three rounds (rounds 2 and 3 = the AvailMem leak check)  [default]
#   --no-run       build disk, fixture and presets, but do not start the emulator
#
# Results (text only, not tracked: tests/results/ is ignored) go to tests/results/KICK[-m0]/. Exit status 1 when a check fails.
#
# The boot disk borrows FailAt, Echo, FileNote, Protect and L:Ram-Handler from the Workbench 1.3 disk
# ($WB13_ADF), and the "oasis" file manager (CMD TREE / CMD MEM dumps) from $OASIS_BIN. It is a local
# test disk only: build/ is not committed and the disk must never be distributed.
set -euo pipefail
cd "$(dirname "$0")"
KICK=${1:-ks13}
SUITE=full
RUN=1
shift || true
while [ $# -gt 0 ]; do
  case "$1" in
    --suite) SUITE=$2; shift ;;
    --no-run) RUN=0 ;;
    *) echo "unknown option $1" >&2; exit 2 ;;
  esac
  shift
done
SHARE=${OSYNC_SHARE:-/mnt/j/amiga/share}
PLAY=${OSYNC_PLAY:-/mnt/j/amiga/play/oasissync}
WB13_ADF=${WB13_ADF:-"/mnt/j/amiga/disks/Workbench v1.3.3 rev 34.34 (1990)(Commodore)(A500-A2000)(Disk 1 of 2)(Workbench).adf"}
OASIS_BIN=${OASIS_BIN:-$HOME/amiga-sw/oasis/build/oasis}
LOCK=${EMU_LOCK:?set EMU_LOCK to the shared emulator lock file (one emulator job at a time, always under flock)}
case "$SUITE" in
  m0)   TESTS=t01; ROUNDS=1; TAG=$KICK-m0 ;;
  full) TESTS=t01,t02,t03,t05,t06,t10; ROUNDS=1,2,3; TAG=$KICK ;;
  perf) TESTS=; ROUNDS=1; TAG=$KICK-perf ;;
  t19)  TESTS=; ROUNDS=1,2; TAG=$KICK-t19 ;;
  t19full) TESTS=t01,t02,t03,t05,t06,t10; ROUNDS=1,2,3; TAG=$KICK-t19full ;;
  *) echo "unknown suite $SUITE" >&2; exit 2 ;;
esac
[ "$KICK" = ks13 ] || [ "$KICK" = ks31 ] || { echo "kick must be ks13 or ks31" >&2; exit 2; }
[ -f "$OASIS_BIN" ] || { echo "need the Oasis binary at $OASIS_BIN (OASIS_BIN)" >&2; exit 2; }

./build.sh >/dev/null
if [ "$SUITE" = perf ]; then
  python3 tools/mkfixture.py "$SHARE" --icon build/oasissync.info --perf
  python3 tools/mkstartup.py --perf > build/startup-sequence
elif [ "$SUITE" = t19 ]; then
  python3 tools/mkfixture.py "$SHARE" --icon build/oasissync.info --t19
  python3 tools/mkstartup.py --t19 > build/startup-sequence
else
  python3 tools/mkfixture.py "$SHARE" --icon build/oasissync.info
  python3 tools/mkstartup.py --tests "$TESTS" --rounds "$ROUNDS" $([ "$SUITE" = t19full ] && echo --memeach) > build/startup-sequence
fi

cp "$OASIS_BIN" build/oasis-ref
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -v "$(dirname "$WB13_ADF"):/wb:ro" -w /src \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc "
  wb='/wb/$(basename "$WB13_ADF")'
  mkdir -p build/c
  for c in FailAt Echo FileNote Protect Rename Delete; do xdftool \"\$wb\" read c/\$c build/c/\$c; done
  xdftool \"\$wb\" read l/Ram-Handler build/c/Ram-Handler
  rm -f build/os-test.adf
  xdftool build/os-test.adf format OasisSyncTest ofs + boot install \
    + write build/oasissync oasissync + write build/oasis-ref oasis + write build/ticks ticks \
    + makedir c + write build/c/FailAt c/FailAt + write build/c/Echo c/Echo \
    + write build/c/FileNote c/FileNote + write build/c/Protect c/Protect \
    + write build/c/Rename c/Rename + write build/c/Delete c/Delete \
    + makedir l + write build/c/Ram-Handler l/Ram-Handler \
    + makedir s + write build/startup-sequence s/startup-sequence >/dev/null"

mkdir -p "$PLAY"
cp build/os-test.adf "$PLAY/os-test.adf"
cp tools/emu-run.ps1 "$PLAY/emu-run.ps1"
for k in ks13 ks31; do
  sed -e 's#^floppy0=.*#floppy0=J:\\amiga\\play\\oasissync\\os-test.adf#' \
      -e 's#^sound_output=.*#sound_output=none#' \
      -e "s#^; oasis test.*#; OasisSync test ($k)#" \
      "/mnt/j/amiga/presets/oasis-$k.uae" > "$PLAY/os-$k.uae"
done
[ $RUN = 1 ] || { echo "ready: $PLAY/os-$KICK.uae"; exit 0; }

# one emulator job at a time, always behind the shared lock (another agent uses the emulator too)
rc=0
flock "$LOCK" powershell.exe -NoProfile -ExecutionPolicy Bypass -File 'J:\amiga\play\oasissync\emu-run.ps1' \
  -Config "J:\\amiga\\play\\oasissync\\os-$KICK.uae" -Done 'J:\amiga\share\os\out\done.txt' -Timeout 1500 || rc=$?
[ $rc = 0 ] || echo "emulator run ended with status $rc (no done.txt = the test disk did not finish)"

# results are written to a temporary directory and then moved into place, never into tracked files
mkdir -p tests/results
tmpd=$(mktemp -d tests/results/.tmp.XXXXXX)
trap 'rm -rf "$tmpd"' EXIT
set +e
if [ "$SUITE" = perf ]; then
  python3 tools/checkperf.py "$SHARE" --kick "$KICK" --results "$tmpd" | tee "$tmpd/checkperf.log"
elif [ "$SUITE" = t19 ] || [ "$SUITE" = t19full ]; then
  python3 tools/checkt19.py "$SHARE" --kick "$KICK" --results "$tmpd" | tee "$tmpd/checkt19.log"
else
  python3 tools/checksync.py "$SHARE" --kick "$KICK" --tests "$TESTS" --rounds "$ROUNDS"     --results "$tmpd" | tee "$tmpd/checksync.log"
fi
rc=${PIPESTATUS[0]}
set -e
find "$tmpd" -type f -exec chmod 644 {} +
chmod 755 "$tmpd"
rm -rf "tests/results/$TAG"
mv "$tmpd" "tests/results/$TAG"
trap - EXIT
exit "$rc"
