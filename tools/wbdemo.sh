#!/bin/bash
# The real-Workbench icon test (LOCAL ONLY: it boots the user's own Workbench disk, which is never copied into the repo
# or the archive). Boots a scratch copy of Workbench 1.3.3 (ks13) or 3.1 (ks31) in WinUAE, with a second floppy that holds
# the release layout (./release.sh --stage), then opens the disk, the OasisSync drawer and starts the tool by DOUBLE-CLICKING
# its icon: the clicks are mouse events fed through input.device by tools/wbclick.c inside the emulated machine, so
# the real Workbench handles them and nothing touches the host's mouse. Screenshots every few seconds go to the play folder.
#
#   tools/wbdemo.sh ks13|ks31 [--no-run] [--seq-only-wait]
#
# Output: /mnt/j/amiga/play/oasissync/wbd/<kick>/shot-NNN-SSS.png and the files the guest writes to Work:os/out/wbd-*.txt.
# One emulator job at a time, under the shared lock: EMU_LOCK=<lockfile> is required.
set -euo pipefail
cd "$(dirname "$0")/.."
KICK=${1:?ks13 or ks31}; shift || true
RUN=1
for a in "$@"; do [ "$a" = --no-run ] && RUN=0; done
LOCK=${EMU_LOCK:?set EMU_LOCK to the shared emulator lock file}
PLAY=${OSYNC_PLAY:-/mnt/j/amiga/play/oasissync}/wbd
SHARE=${OSYNC_SHARE:-/mnt/j/amiga/share}
WBDIR="/mnt/j/amiga/adf_cd-roms_games/ROMS - Commodore Amiga - 4of4 - AxelF6/Operating Systems/Workbench"
if [ "$KICK" = ks13 ]; then
  WBADF=${WB_ADF:-"/mnt/j/amiga/disks/Workbench v1.3.3 rev 34.34 (1990)(Commodore)(A500-A2000)(Disk 1 of 2)(Workbench).adf"}
else
  WBADF=${WB_ADF:-"$WBDIR/Workbench v3.1 rev 40.42 (1994)(Commodore)(M10)(Disk 2 of 6)(Workbench)[!].adf"}
fi
[ -f "$WBADF" ] || { echo "no Workbench disk at $WBADF" >&2; exit 2; }
IMG=${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}
mkdir -p "$PLAY/$KICK" build/wbd
./release.sh --stage build/wbd/root >/dev/null
R=build/wbd/root
# window and icon places (Workbench screen pixels): the disk icon top right, the drawer icon in the disk window, the tool
# icon in the drawer window; wbclick aims at the middle of each icon (window left + 4, top + 11 for the title bar)
python3 tools/mkicon.py --disk --pos 560 20 --window 20 30 360 130 art/drawer.txt $R/Disk.info
python3 tools/mkicon.py --drawer --pos 20 10 --window 60 60 480 140 art/drawer.txt $R/OasisSync.info
python3 tools/mkicon.py --tooltype 'PREFS=S:OasisSync.prefs' --tooltype 'PRIORITY=-5' --pos 20 10 art/icon.txt $R/OasisSync/OasisSync.info 8192
python3 tools/mkicon.py --project SYS:Utilities/More --pos 170 10 art/readme-icon.txt $R/OasisSync/OasisSync.readme.info
python3 tools/mkicon.py --project SYS:Utilities/More --pos 320 10 art/prefs-icon.txt $R/OasisSync/OasisSync.prefs.info
python3 tools/mkicon.py --drawer --pos 20 60 --window 60 60 300 100 art/drawer.txt $R/OasisSync/WBStartup.info
cp build/wbclick $R/wbclick
cp build/oasissync $R/oasissync-cli
# click places, as wbclick wants them. Measured with WBD_CAL=1 (a ladder of MOVEs, screenshots): the pointer tip lands
# at (sent x + 64, sent y + 61) in the pixels of the WinUAE window capture, 1:1. Step 1: the disk icon, 2: the drawer
# in the disk window, 3: the tool in the drawer window. Override with WBD_C1..3="x y" while finding the places.
C1=${WBD_C1:-"590 104"}
C2=${WBD_C2:-"76 121"}
C3=${WBD_C3:-"101 179"}
if [ -n "${WBD_CAL:-}" ]; then   # calibration: only move the pointer along a ladder, 5 s apart (one screenshot each)
  { echo "failat 21"; echo "wait 25"
    for p in 100,100 100,200 100,300 100,400 300,100 300,200 300,300 300,400 500,200; do echo "DF1:wbclick MOVE ${p%,*} ${p#*,}"; echo "wait 5"; done
    echo "echo >Work:os/out/wbd-done.txt done"; } > $R/wbd-seq
else
cat > $R/wbd-seq <<EOF
failat 21
echo >Work:os/out/wbd-start.txt "wbd start"
wait 25
DF1:wbclick MOVE 300 100
wait 2
DF1:wbclick DOUBLE $C1
wait 6
DF1:wbclick DOUBLE $C2
wait 6
DF1:wbclick DOUBLE $C3
wait 12
DF1:oasissync-cli >Work:os/out/wbd-status.txt STATUS
newcli "CON:20/150/600/90/OasisSync" from DF1:wbd-cli
wait 8
echo >Work:os/out/wbd-done.txt "done"
EOF
fi
cat > $R/wbd-cli <<'EOF'
DF1:oasissync-cli STATUS
EOF
rm -f build/wbd/demo.adf
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src "$IMG" sh -euc "xdftool build/wbd/demo.adf format OasisSync ofs + pack build/wbd/root >/dev/null"
cp "$WBADF" build/wbd/wb.adf
chmod u+w build/wbd/wb.adf
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src "$IMG" sh -euc "
  xdftool build/wbd/wb.adf read s/startup-sequence build/wbd/startup-orig"
python3 - "$KICK" <<'EOF'
import sys
k = sys.argv[1]
s = open('build/wbd/startup-orig', encoding='latin-1').read().replace('\r', '')
hook = 'run >NIL: execute DF1:wbd-seq\n'
lines = s.split('\n')
out, done = [], False
for ln in lines:
    low = ln.strip().lower()
    if not done and (low.startswith('endcli') or low.startswith('loadwb')) and k == 'ks13' and low.startswith('endcli'):
        out.append(hook); done = True
    out.append(ln)
if not done:                                  # no endcli (3.1): put it after LoadWB
    out = []
    for ln in lines:
        out.append(ln)
        if ln.strip().lower().startswith('loadwb'):
            out.append(hook); done = True
open('build/wbd/startup-new', 'w', encoding='latin-1', newline='\n').write('\n'.join(out))
print('hook inserted' if done else 'NO HOOK')
EOF
cat > build/wbd/OasisSync.prefs <<EOF
; the Workbench test: S:OasisSync.prefs of the scratch Workbench disk
JOB "Demo" SOURCE "OasisSync:OasisSync" TARGET "RAM:Mirror" EVERY 5
LOG "Work:os/out/wbd.log"
EOF
# 1.3: the hook goes into the startup-sequence; 3.1 runs S:User-Startup by itself, so the hook goes there
printf '%s\n' 'run >NIL: execute DF1:wbd-seq' > build/wbd/user-startup
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src "$IMG" sh -euc "
  if [ $KICK = ks13 ]; then
    xdftool build/wbd/wb.adf delete s/startup-sequence
    xdftool build/wbd/wb.adf write build/wbd/startup-new s/startup-sequence
  else
    xdftool build/wbd/wb.adf write build/wbd/user-startup s/User-Startup
  fi
  xdftool build/wbd/wb.adf write build/wbd/OasisSync.prefs s/OasisSync.prefs
  xdftool build/wbd/wb.adf list s | head"
cp build/wbd/wb.adf "$PLAY/wb-$KICK.adf"
cp build/wbd/demo.adf "$PLAY/demo-$KICK.adf"
cp tools/emu-shots.ps1 "$PLAY/emu-shots.ps1"
sed -e "s#^floppy0=.*#floppy0=J:\\\\amiga\\\\play\\\\oasissync\\\\wbd\\\\wb-$KICK.adf#" \
    -e 's#^sound_output=.*#sound_output=none#' -e 's#^nr_floppies=.*#nr_floppies=2#' \
    "/mnt/j/amiga/presets/oasis-$KICK.uae" > "$PLAY/wbd-$KICK.uae"
printf '%s\n' "floppy1=J:\\amiga\\play\\oasissync\\wbd\\demo-$KICK.adf" 'floppy1type=0' >> "$PLAY/wbd-$KICK.uae"
rm -f "$SHARE/os/out/wbd-"*.txt "$SHARE/os/out/wbd.log"
mkdir -p "$SHARE/os/out"
[ $RUN = 1 ] || { echo "ready: $PLAY/wbd-$KICK.uae"; exit 0; }
flock "$LOCK" powershell.exe -NoProfile -ExecutionPolicy Bypass -File "J:\\amiga\\play\\oasissync\\wbd\\emu-shots.ps1" \
  -Config "J:\\amiga\\play\\oasissync\\wbd\\wbd-$KICK.uae" -Done 'J:\amiga\share\os\out\wbd-done.txt' \
  -OutDir "J:\\amiga\\play\\oasissync\\wbd\\$KICK" -Timeout "${EMU_TIMEOUT:-240}" -Every 4 -First 15 || echo "emulator run ended with status $?"
ls "$PLAY/$KICK" | wc -l
for f in "$SHARE"/os/out/wbd-*.txt "$SHARE/os/out/wbd.log"; do [ -f "$f" ] && { echo "--- $f"; cat "$f"; }; done
