#!/bin/bash
# OasisSync emulator test (SPEC section 11): builds the program, makes the fixture in the emulator's
# Work: folder, builds a boot disk whose startup-sequence runs "oasissync RUN" for each test, runs
# WinUAE (under the shared emulator lock) and checks the result trees on the PC with checksync.py.
#
#   ./testsync.sh ks13|ks31 [--suite m0|full] [--no-run]
#
#   --suite m0     only T01, one round (the M0 harness proof)
#   --suite daemon the M3 daemon suite (tools/checkdaemon.py): START/STATUS/NOW/PAUSE/STOP, IPC, prefs errors,
#                  RELOAD, idle cost, the 60 s schedule, STOP during a copy, log cap, Workbench start, ABOUT/PALMS
#   --suite snap   the M4 snapshot suite (tools/checksnap.py): LhA stand-ins, missing LhA, failing LhA, STOP while LhA runs, dated
#                  names, foreground NOW, memory over three rounds, fatal start-up errors of a Workbench start
#   --suite perf   throughput: OasisSync RUN against Oasis's own COPY (tools/checkperf.py)
#   --suite t19    the AvailMem bisection of T19 (tools/checkt19.py): one stage at a time, two rounds
#   --suite t19full  the full M1 sequence with an AvailMem dump after every single command
#   --suite full   T01-T06 T10 and the M2 tests T07 T08 T09 T11-T14 T19a, three rounds (rounds 2 and 3 = the
#                  AvailMem leak check)  [default]
#   --suite m2     only the M2 tests (T07 T08 T09 T11 T12 T13 T14 T19a), three rounds
#   --only t01,t09 run just these tests (results in KICK-only); --rounds 1,2 choose the rounds
#                  (daemon suite: --rounds 10 = ten START/STOP rounds, the leak loop; default 3)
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
ONLY=
ROUNDSOPT=
shift || true
while [ $# -gt 0 ]; do
  case "$1" in
    --suite) SUITE=$2; shift ;;
    --only) ONLY=$2; shift ;;
    --rounds) ROUNDSOPT=$2; shift ;;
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
  full) TESTS=t01,t02,t03,t05,t06,t10,t07,t08,t09,t11,t12a,t12b,t12c,t12d,t12e,t13a,t13b,t14,t19a; ROUNDS=1,2,3; TAG=$KICK ;;
  m2)   TESTS=t07,t08,t09,t11,t12a,t12b,t12c,t12d,t12e,t13a,t13b,t14,t19a; ROUNDS=1,2,3; TAG=$KICK-m2 ;;
  perf) TESTS=; ROUNDS=1; TAG=$KICK-perf ;;
  daemon) TESTS=; ROUNDS=1,2,3; TAG=$KICK-daemon ;;
  snap) TESTS=; ROUNDS=1,2,3; TAG=$KICK-snap ;;
  t19)  TESTS=; ROUNDS=1,2; TAG=$KICK-t19 ;;
  t19full) TESTS=t01,t02,t03,t05,t06,t10; ROUNDS=1,2,3; TAG=$KICK-t19full ;;
  *) echo "unknown suite $SUITE" >&2; exit 2 ;;
esac
[ -z "$ONLY" ] || { TESTS=$ONLY; TAG=$TAG-only; }
[ -z "$ROUNDSOPT" ] || ROUNDS=$ROUNDSOPT
# daemon suite: --rounds N (a plain number) runs N START/STOP rounds (the ten-round leak loop); a list counts its entries
DROUNDS=$(echo "$ROUNDS" | tr , " " | wc -w)
case "$ROUNDS" in *,*) ;; *[!0-9]*|"") ;; *) DROUNDS=$ROUNDS ;; esac
[ "$KICK" = ks13 ] || [ "$KICK" = ks31 ] || { echo "kick must be ks13 or ks31" >&2; exit 2; }
[ -f "$OASIS_BIN" ] || { echo "need the Oasis binary at $OASIS_BIN (OASIS_BIN)" >&2; exit 2; }

./build.sh >/dev/null
# OSYNC_BIN_OVERRIDE=<file>: test an older or other build of the program with the new suite (how a red run is made)
[ -z "${OSYNC_BIN_OVERRIDE:-}" ] || cp "$OSYNC_BIN_OVERRIDE" build/oasissync
if [ "$SUITE" = perf ]; then
  python3 tools/mkfixture.py "$SHARE" --icon build/oasissync.info --perf
  python3 tools/mkstartup.py --perf > build/startup-sequence
elif [ "$SUITE" = daemon ]; then
  python3 tools/mkfixture.py "$SHARE" --icon build/oasissync.info --daemon --rounds "$DROUNDS"
  cp build/oasissync "$SHARE/os/dm/wb/oasissync"              # the Workbench start: the program and an icon with tool types
  python3 tools/mkicon.py --tooltype 'PREFS=Work:os/dm/prefs/wb.prefs' --tooltype 'PRIORITY=-3' art/icon.txt "$SHARE/os/dm/wb/oasissync.info" 8192
  python3 tools/mkstartup.py --daemon --rounds "$DROUNDS" > build/startup-sequence
elif [ "$SUITE" = snap ]; then
  python3 tools/mkfixture.py "$SHARE" --icon build/oasissync.info --snap
  for f in fakelha fakelhafail fakelhaslow; do cp build/$f "$SHARE/os/sn/bin/$f"; done
  for d in wbA wbB; do cp build/oasissync "$SHARE/os/sn/$d/oasissync"; done
  python3 tools/mkicon.py --tooltype 'PREFS=Work:os/sn/nofile.prefs' art/icon.txt "$SHARE/os/sn/wbA/oasissync.info" 8192
  python3 tools/mkicon.py --tooltype 'PREFS=Work:os/sn/prefs/wbb.prefs' art/icon.txt "$SHARE/os/sn/wbB/oasissync.info" 8192
  python3 tools/mkstartup.py --snap > build/startup-sequence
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
  for c in Execute FailAt Echo FileNote Protect Rename Delete Run Wait; do xdftool \"\$wb\" read c/\$c build/c/\$c; done
  xdftool \"\$wb\" read l/Ram-Handler build/c/Ram-Handler
  xdftool \"\$wb\" read libs/icon.library build/c/icon.library
  rm -f build/os-test.adf
  xdftool build/os-test.adf format OasisSyncTest ofs + boot install \
    + write build/oasissync oasissync + write build/oasissync-count oasissync-count + write build/oasis-ref oasis + write build/ticks ticks \
    + write build/spin spin + write build/wbstart wbstart + write build/ipcsend ipcsend + write build/tstate tstate \
    + makedir c + write build/c/Execute c/Execute + write build/c/FailAt c/FailAt + write build/c/Echo c/Echo \
    + write build/c/FileNote c/FileNote + write build/c/Protect c/Protect \
    + write build/c/Rename c/Rename + write build/c/Delete c/Delete \
    + write build/c/Run c/Run + write build/c/Wait c/Wait + write build/fakelha c/LhA \
    + makedir l + write build/c/Ram-Handler l/Ram-Handler \
    + makedir libs + write build/c/icon.library libs/icon.library \
    + makedir s + write build/startup-sequence s/startup-sequence >/dev/null
  rm -f build/os-full.adf
  xdftool build/os-full.adf format OasisFull ofs >/dev/null"

mkdir -p "$PLAY"
cp build/os-test.adf "$PLAY/os-test.adf"
cp build/os-full.adf "$PLAY/os-full.adf"       # DF1: a small floppy for T08 (disk full)
cp tools/emu-run.ps1 "$PLAY/emu-run.ps1"
for k in ks13 ks31; do
  sed -e 's#^floppy0=.*#floppy0=J:\\amiga\\play\\oasissync\\os-test.adf#' \
      -e 's#^sound_output=.*#sound_output=none#' \
      -e "s#^; oasis test.*#; OasisSync test ($k)#" \
      -e 's#^nr_floppies=.*#nr_floppies=3#' \
      "/mnt/j/amiga/presets/oasis-$k.uae" > "$PLAY/os-$k.uae"
  # T07: a read-only directory volume ROV:; T08: DF1 = the small floppy; T14: DF2 = a drive with no disk
  printf '%s\n' 'floppy1=J:\amiga\play\oasissync\os-full.adf' 'floppy1type=0' 'floppy2type=0' \
    'filesystem2=ro,DH1:ROV:J:\amiga\share\os\ro,-128' 'uaehf1=dir,ro,DH1:ROV:J:\amiga\share\os\ro,-128' \
    >> "$PLAY/os-$k.uae"
done
[ $RUN = 1 ] || { echo "ready: $PLAY/os-$KICK.uae"; exit 0; }

# one emulator job at a time, always behind the shared lock (another agent uses the emulator too)
rc=0
flock "$LOCK" powershell.exe -NoProfile -ExecutionPolicy Bypass -File 'J:\amiga\play\oasissync\emu-run.ps1' \
  -Config "J:\\amiga\\play\\oasissync\\os-$KICK.uae" -Done 'J:\amiga\share\os\out\done.txt' -Timeout "${EMU_TIMEOUT:-1500}" || rc=$?
[ $rc = 0 ] || echo "emulator run ended with status $rc (no done.txt = the test disk did not finish)"

# results are written to a temporary directory and then moved into place, never into tracked files
mkdir -p tests/results
tmpd=$(mktemp -d tests/results/.tmp.XXXXXX)
trap 'rm -rf "$tmpd"' EXIT
set +e
if [ "$SUITE" = perf ]; then
  python3 tools/checkperf.py "$SHARE" --kick "$KICK" --results "$tmpd" | tee "$tmpd/checkperf.log"
elif [ "$SUITE" = daemon ]; then
  python3 tools/checkdaemon.py "$SHARE" --kick "$KICK" --rounds "$DROUNDS" --results "$tmpd" | tee "$tmpd/checkdaemon.log"
elif [ "$SUITE" = snap ]; then
  python3 tools/checksnap.py "$SHARE" --kick "$KICK" --results "$tmpd" | tee "$tmpd/checksnap.log"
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
