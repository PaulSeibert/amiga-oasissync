#!/bin/bash
# Build the release archive dist/oasissync.lha and its readme dist/oasissync.readme (runs ./build.sh first).
# The Aminet name is lower case and the same for both files; inside the archive the product keeps its own name:
#   OasisSync.info                       drawer icon
#   OasisSync/OasisSync                  the program         OasisSync/OasisSync.info      its icon (tool types PREFS=, PRIORITY=)
#   OasisSync/OasisSync.readme           Aminet readme       OasisSync/OasisSync.readme.info   opens it with More
#   OasisSync/OasisSync.prefs            example prefs       OasisSync/OasisSync.prefs.info    opens it with More
#   OasisSync/Screenshot.png             a WinUAE capture (docs/media/Screenshot.png)
#   OasisSync/WBStartup.info + OasisSync/WBStartup/OasisSync.info
#                                        the icon for SYS:WBStartup (Workbench 2.0+), tool types incl. DONOTWAIT
# It refuses to run while OasisSync.readme still has a @@ marker or the DRAFT line, while the screenshot is missing, and
# it checks the result (tests/check-release.sh): readme format, version, archive listing, nothing that must not be shipped.
#
#   ./release.sh              the release
#   ./release.sh --stage DIR  only lay the files out in DIR (the archive's tree; used by the local Workbench icon test,
#                             which needs no readme or screenshot checks)
set -euo pipefail
cd "$(dirname "$0")"
NAME=oasissync

stage() {                                # $1 = the directory that becomes the archive's root
  local d=$1
  rm -rf "$d"
  mkdir -p "$d/OasisSync/WBStartup"
  cp build/oasissync "$d/OasisSync/OasisSync"
  cp build/oasissync.info "$d/OasisSync/OasisSync.info"
  cp OasisSync.readme "$d/OasisSync/OasisSync.readme"
  cp examples/OasisSync.prefs "$d/OasisSync/OasisSync.prefs"
  [ ! -s docs/media/Screenshot.png ] || cp docs/media/Screenshot.png "$d/OasisSync/Screenshot.png"
  python3 tools/mkicon.py --drawer art/drawer.txt "$d/OasisSync.info"
  python3 tools/mkicon.py --drawer art/drawer.txt "$d/OasisSync/WBStartup.info"
  python3 tools/mkicon.py --tooltype 'PREFS=S:OasisSync.prefs' --tooltype 'PRIORITY=-5' --tooltype 'DONOTWAIT' \
    art/icon.txt "$d/OasisSync/WBStartup/OasisSync.info" 8192
  python3 tools/mkicon.py --project SYS:Utilities/More art/readme-icon.txt "$d/OasisSync/OasisSync.readme.info"
  python3 tools/mkicon.py --project SYS:Utilities/More art/prefs-icon.txt "$d/OasisSync/OasisSync.prefs.info"
}

if [ "${1:-}" = "--stage" ]; then
  ./build.sh >/dev/null
  stage "${2:?--stage needs a directory}"
  echo "staged in $2"
  exit 0
fi
if grep -q -e '@@' -e 'DRAFT' OasisSync.readme; then
  echo "release.sh: OasisSync.readme is still a draft (@@ markers or DRAFT line)." >&2
  exit 1
fi
if [ ! -s docs/media/Screenshot.png ]; then
  echo "release.sh: docs/media/Screenshot.png is missing (a WinUAE capture; every Aminet release carries one)." >&2
  exit 1
fi
./build.sh >/dev/null
rm -rf dist
mkdir -p dist
stage dist/stage
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD/dist/stage:/stage" -v "$PWD/dist:/dist" -w /stage \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc "
  lha -aq /dist/$NAME.lha OasisSync.info OasisSync/OasisSync OasisSync/OasisSync.info OasisSync/OasisSync.readme OasisSync/OasisSync.readme.info \
    OasisSync/OasisSync.prefs OasisSync/OasisSync.prefs.info OasisSync/Screenshot.png OasisSync/WBStartup.info OasisSync/WBStartup/OasisSync.info
  lha -l /dist/$NAME.lha"
rm -rf dist/stage
cp OasisSync.readme dist/$NAME.readme
echo "Short: length $(awk '/^Short:/{sub(/^Short: */,""); print length}' OasisSync.readme) (max 40)"
ls -l dist
bash tests/check-release.sh
