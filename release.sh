#!/bin/bash
# Build the release archive dist/OasisSync.lha (runs ./build.sh first):
#   OasisSync.info                 drawer icon
#   OasisSync/OasisSync            the program      OasisSync/OasisSync.info       its icon
#   OasisSync/OasisSync.readme     Aminet readme    OasisSync/OasisSync.readme.info  opens it with More
#   OasisSync/OasisSync.prefs      example prefs
# Also puts OasisSync.readme (Aminet wants it next to the archive) in dist/.
set -euo pipefail
cd "$(dirname "$0")"
if grep -q -e '@@' -e 'DRAFT' OasisSync.readme; then
  echo "release.sh: OasisSync.readme is still a draft (@@ markers or DRAFT line)." >&2
  exit 1
fi
./build.sh >/dev/null
rm -rf dist
mkdir -p dist/OasisSync
cp build/oasissync dist/OasisSync/OasisSync
cp build/oasissync.info dist/OasisSync/OasisSync.info
cp OasisSync.readme dist/OasisSync/OasisSync.readme
cp examples/OasisSync.prefs dist/OasisSync/OasisSync.prefs
python3 tools/mkicon.py --drawer art/drawer.txt dist/OasisSync.info
python3 tools/mkicon.py --project SYS:Utilities/More art/readme-icon.txt dist/OasisSync/OasisSync.readme.info
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD/dist:/dist" -w /dist \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc '
  lha -aq OasisSync.lha OasisSync.info OasisSync/OasisSync OasisSync/OasisSync.info OasisSync/OasisSync.readme OasisSync/OasisSync.readme.info OasisSync/OasisSync.prefs
  lha -l OasisSync.lha'
rm -rf dist/OasisSync dist/OasisSync.info
cp OasisSync.readme dist/
echo "Short: length $(awk '/^Short:/{sub(/^Short: */,""); print length}' OasisSync.readme) (max 40)"
ls -l dist
