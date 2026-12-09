#!/bin/bash
# Banned-call check (SPEC section 5, Appendix A): the nix13 headers still declare calls that do not
# exist on Kickstart 1.3 (V36 and later), so the compiler cannot catch them. Comments are removed
# with the preprocessor first (a comment may say "no ExAll"), then every banned name is searched
# as a whole word. --selftest plants banned calls and expects them to be found.
set -uo pipefail
cd "$(dirname "$0")/.."
BANNED='ExAll|ExAllEnd|CreateMsgPort|DeleteMsgPort|CreateIORequest|DeleteIORequest|AllocVec|FreeVec|GetSysTime|ReadEClock|ReadArgs|FreeArgs|Printf|VPrintf|FPrintf|PutStr|FPuts|VFPrintf|SetFileDate|Inhibit|MatchPattern|MatchFirst|MatchNext|MatchEnd|ParsePattern|SystemTags|System|NameFromLock|NameFromFH|AddPart|FilePart|PathPart|SameLock|ParentOfFH|ExamineFH|LockDosList|UnLockDosList|FindDosEntry|AllocDosObject|FreeDosObject|CheckSignal|SetFileSize|ChangeMode|CreateNewProc|GetCurrentDirName|GetProgramName|GetArgStr|SetArgStr|Fault|SplitName|SetOwner|MakeLink|ReadLink|GetDeviceProc|FreeDeviceProc|ObtainSemaphore|AddIntServer|OpenLibraryTags|CxBase|OpenWindowTags|GetVisualInfo|AslBase|AllocAslRequest'
scan() {   # files...
  local hit=0 f
  for f in "$@"; do
    gcc -fpreprocessed -dD -E -x c "$f" 2>/dev/null | grep -n -w -E "$BANNED" | sed "s#^#$f: #" && hit=1
  done
  return $hit
}
if [ "${1:-}" = "--selftest" ]; then
  t=$(mktemp -d)
  printf 'void f(void){ ExAll(0,0,0,0,0); Printf("x"); }\n/* ExAll in a comment is fine */\n' > "$t/bad.c"
  printf 'void g(void){ Lock(0,0); /* no ExAll here */ }\n' > "$t/ok.c"
  scan "$t/bad.c" > "$t/out" ; r1=$?
  scan "$t/ok.c" > "$t/out2" ; r2=$?
  rm -rf "$t"
  if [ $r1 = 1 ] && [ $r2 = 0 ]; then echo "PASS selftest: planted ExAll and Printf found, comment ignored"; exit 0; fi
  echo "FAIL selftest (bad=$r1 ok=$r2)"; exit 1
fi
if scan src/*.c src/*.h tools/ticks.c tools/wbstart.c tools/spin.c tools/ipcsend.c tools/tstate.c; then echo "PASS no banned (V36+) call in src/"; exit 0; fi
echo "FAIL banned calls above"; exit 1
