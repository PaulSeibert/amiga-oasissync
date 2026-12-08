#!/bin/bash
# Build OasisSync (AmigaOS 1.3+, 68000) into build/. Not buildable until milestone M1.
# Needs Docker (amigadev/crosstools:m68k-amigaos: bebbo GCC + xdftool) and Python 3.
set -euo pipefail
cd "$(dirname "$0")"
if [ ! -f src/main.c ]; then
  echo "oasissync: no source yet. See docs/SPEC.md section 12 (milestones M0-M5)." >&2
  exit 1
fi
mkdir -p build
python3 tools/mkicon.py art/icon.txt build/oasissync.info 8192
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc '
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -Os -Wall -Wextra -Wno-unused-parameter -s -Isrc \
    -o build/oasissync src/*.c'
ls -l build/oasissync
