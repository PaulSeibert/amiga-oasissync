#!/bin/bash
# Build OasisSync (AmigaOS 1.3+, 68000) into build/:
#   build/oasissync        the program          build/oasissync.info   its Workbench icon
#   build/oasissync-count  the same program with an AllocMem counter (test T19a only, never shipped)
#   build/ticks            test helper (prints the DateStamp; used to time runs on the test disk)
#   build/fakelha, fakelhafail, fakelhaslow  stand-ins for LhA (the snapshot tests; never shipped)
#   build/wbclick          test helper: mouse events through input.device (the Workbench double-click test; never shipped)
#   build/wbstart, build/spin, build/ipcsend, build/tstate  test helpers: start a program as Workbench does (T20);
#                          the idle-cost meter and a task list (T18); one raw message to OasisSync.port (T16)
# Needs Docker (amigadev/crosstools:m68k-amigaos: bebbo GCC + xdftool) and Python 3.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
python3 tools/mkicon.py --tooltype 'PREFS=S:OasisSync.prefs' --tooltype 'PRIORITY=-5' art/icon.txt build/oasissync.info 8192
docker run --rm -e OSYNC_CFLAGS -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc '
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -Os -Wall -Wextra -Wno-unused-parameter -s -Isrc \
    -ffunction-sections -fdata-sections -Wl,--gc-sections \
    ${OSYNC_CFLAGS:-} -o build/oasissync src/*.c
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -Os -Wall -s -o build/ticks tools/ticks.c
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -Os -Wall -s -o build/wbstart tools/wbstart.c
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -Os -Wall -s -o build/spin tools/spin.c
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -Os -Wall -s -o build/wbclick tools/wbclick.c
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -Os -Wall -s -DMODE=0 -o build/fakelha tools/fakelha.c
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -Os -Wall -s -DMODE=1 -o build/fakelhafail tools/fakelha.c
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -Os -Wall -s -DMODE=2 -o build/fakelhaslow tools/fakelha.c
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -Os -Wall -s -Isrc -o build/ipcsend tools/ipcsend.c src/util.c
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -Os -Wall -s -Isrc -o build/tstate tools/tstate.c src/util.c
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -Os -Wall -Wextra -Wno-unused-parameter -s -Isrc \
    -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -DOSYNC_COUNT_ALLOC -include tools/countalloc.h -o build/oasissync-count src/*.c'
ls -l build/oasissync build/oasissync-count build/fakelha build/fakelhafail build/fakelhaslow build/ticks build/wbstart build/spin build/ipcsend build/tstate
