#!/bin/bash
# Release checks (SPEC section 12, publishing.md "Aminet submission"). Run by release.sh after the archive is built.
#   tests/check-release.sh              check OasisSync.readme, dist/oasissync.lha, dist/oasissync.readme and the repo audit
#   tests/check-release.sh --selftest   prove the readme checks can fail (planted bad readmes)
# Checks: readme format (Short: first line and at most 40 characters, no line over 78 columns, LF only, mandatory fields,
# Uploader is the placeholder), the version equals src/version.h and the $VER string of the binary, the archive listing has
# every expected file and no ROM, ADF or Workbench file, base names match, the screenshot is a small PNG listed in the readme,
# and the audit: no e-mail address but the noreply and the placeholder, no "claude" or "anthropic" in tracked files or in
# the history, only the noreply identity as author and committer.
set -uo pipefail
cd "$(dirname "$0")/.."
rc=0
fail() { echo "FAIL $*"; rc=1; }
pass() { echo "PASS $*"; }

readme_checks() {                        # $1 = a readme file
  local f=$1 s
  if [ "$(head -n 1 "$f" | cut -c1-6)" = "Short:" ]; then pass "$f: Short: is the first line"; else fail "$f: Short: is not the first line"; fi
  s=$(awk '/^Short:/{sub(/^Short: */,""); print length; exit}' "$f")
  if [ "${s:-99}" -le 40 ]; then pass "$f: Short is $s characters (max 40)"; else fail "$f: Short is ${s:-?} characters (max 40)"; fi
  if awk 'length($0) > 78 { bad = 1 } END { exit bad }' "$f"; then pass "$f: no line over 78 columns"; else
    fail "$f: line over 78 columns: $(awk 'length($0) > 78 { print NR; exit }' "$f")"; fi
  if grep -q $'\r' "$f"; then fail "$f: has CR characters (LF only)"; else pass "$f: LF line endings only"; fi
  for k in Short Uploader Type Architecture; do
    if grep -q "^$k:" "$f"; then pass "$f: has $k:"; else fail "$f: no $k: field"; fi
  done
  if grep -q '^Uploader: .*<your@email.here>' "$f"; then pass "$f: Uploader is the placeholder"; else fail "$f: Uploader is not the placeholder <your@email.here>"; fi
  if grep -q -e '@@' -e 'DRAFT' "$f"; then fail "$f: a @@ marker or the DRAFT line is still there"; else pass "$f: no @@ marker, no DRAFT line"; fi
}

if [ "${1:-}" = "--selftest" ]; then
  t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
  good='Short:        Background one-way folder mirror daemon
Author:       X
Uploader:     X <your@email.here>
Type:         util/dir
Architecture: m68k-amigaos >= 1.3

text'
  printf '%s\n' "$good" > "$t/good"
  printf '%s\n' "$good" | sed 's/^Short:        Background one-way folder mirror daemon/Short:        Background one-way folder mirror daemon for the Amiga/' > "$t/long-short"
  printf '%s\nthis line is long %s\n' "$good" "$(printf 'x%.0s' $(seq 1 70))" > "$t/long-line"
  printf '%s\r\n' "$good" > "$t/crlf"
  printf '%s\n[DRAFT: x]\n' "$good" > "$t/draft"
  printf '%s\n' "$good" | sed "s/<your@email.here>/someone$(printf @)example.org/" > "$t/email"
  printf '%s\n' "$good" | sed '1d' > "$t/short-missing"
  out=$(readme_checks "$t/good" 2>&1); echo "$out" | grep -q FAIL && { echo "FAIL selftest: the good readme was refused"; echo "$out"; exit 1; }
  for bad in long-short long-line crlf draft email short-missing; do
    out=$(readme_checks "$t/$bad" 2>&1)
    if echo "$out" | grep -q '^FAIL'; then echo "PASS selftest: $bad is refused"; else echo "FAIL selftest: $bad was not refused"; exit 1; fi
  done
  exit 0
fi

readme_checks OasisSync.readme
ver=$(sed -n 's/^#define OSYNC_VER  "\(.*\)"/\1/p' src/version.h)
if grep -q "^Version:  *$ver\$" OasisSync.readme; then pass "readme Version: $ver equals src/version.h"; else fail "readme Version: is not $ver"; fi
if grep -a -q "\$VER: OasisSync $ver " build/oasissync; then pass "the binary carries \$VER: OasisSync $ver"; else fail "no \$VER: OasisSync $ver in build/oasissync"; fi
if [ -s dist/oasissync.lha ] && [ -s dist/oasissync.readme ]; then pass "dist has oasissync.lha and oasissync.readme (same base name, lower case, under 30 characters)"; else fail "dist/oasissync.lha or dist/oasissync.readme is missing"; fi
if cmp -s OasisSync.readme dist/oasissync.readme; then pass "dist/oasissync.readme is OasisSync.readme"; else fail "dist/oasissync.readme differs from OasisSync.readme"; fi

lst=$(mktemp); trap 'rm -f "$lst"' EXIT
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD/dist:/dist" -w /dist "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" lha -l oasissync.lha > "$lst" 2>&1
for f in OasisSync.info OasisSync/OasisSync OasisSync/OasisSync.info OasisSync/OasisSync.readme OasisSync/OasisSync.readme.info \
         OasisSync/OasisSync.prefs OasisSync/OasisSync.prefs.info OasisSync/Screenshot.png OasisSync/WBStartup.info OasisSync/WBStartup/OasisSync.info; do
  if grep -q -- " $f\$" "$lst"; then pass "archive lists $f"; else fail "archive does not list $f"; fi
done
if grep -i -E '\.(rom|adf|dms|adz)$|kickstart|workbench|\.library|ram-handler' "$lst" | grep -q .; then
  fail "the archive lists a ROM, disk image or Workbench file: $(grep -i -E '\.(rom|adf|dms|adz)$|kickstart|workbench|\.library|ram-handler' "$lst" | head -3)"
else pass "no ROM, ADF or Workbench file in the archive"; fi
n=$(sed -n 's/^ *Total *\([0-9]*\) files.*/\1/p' "$lst")
pass "archive has $n files (lha -l: $(tail -n 1 "$lst" | sed 's/  */ /g'))"
sz=$(stat -c %s docs/media/Screenshot.png)
if head -c 4 docs/media/Screenshot.png | grep -q PNG; then pass "Screenshot.png is a PNG"; else fail "Screenshot.png is not a PNG"; fi
if [ "$sz" -lt 61440 ]; then pass "Screenshot.png is $sz bytes (under 60 KB)"; else fail "Screenshot.png is $sz bytes (60 KB is the limit)"; fi
if grep -q 'Screenshot.png' OasisSync.readme; then pass "the readme lists Screenshot.png"; else fail "the readme does not mention Screenshot.png"; fi
if grep -q '^Screenshots' OasisSync.readme && grep -q '^  https://github.com/PaulSeibert/amiga-oasissync/tree/main/docs/media$' OasisSync.readme; then pass "the readme has the Screenshots line and the docs/media URL"; else fail "no Screenshots line with the docs/media URL in the readme"; fi

# audit: tracked files and history
files=$(git ls-files)
if grep -l -i -E 'claude|anthropic' $files 2>/dev/null | grep -v '^tests/check-release.sh$' | grep -q .; then fail "claude or anthropic in a tracked file: $(grep -l -i -E 'claude|anthropic' $files | grep -v '^tests/check-release.sh$' | head -3)"; else pass "no claude or anthropic in the tracked files"; fi
bad=$(grep -h -o -E '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]+' $files 2>/dev/null | sort -u | grep -v -x -e '52512702+PaulSeibert@users.noreply.github.com' -e 'your@email.here')
if [ -n "$bad" ]; then fail "e-mail address in a tracked file: $bad"; else pass "no e-mail address in the tracked files but the noreply and the placeholder"; fi
if [ "$(git log --all --format=%B | grep -c -i -E 'claude|anthropic|co-authored-by')" = 0 ]; then pass "no claude, anthropic or Co-Authored-By in any commit message"; else fail "claude, anthropic or Co-Authored-By in a commit message"; fi
ids=$(git log --all --format='%ae%n%ce' | sort -u)
if [ "$ids" = "52512702+PaulSeibert@users.noreply.github.com" ]; then pass "every author and committer is the noreply identity"; else fail "other author or committer addresses: $ids"; fi
[ $rc = 0 ] && echo "RELEASE CHECK PASSED" || echo "RELEASE CHECK FAILED"
exit $rc
