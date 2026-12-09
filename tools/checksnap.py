#!/usr/bin/env python3
"""Check the results of `testsync.sh ks13|ks31 --suite snap` on the PC (SPEC section 10 and 11: the LhA snapshot, T22 is the
Oasis hook and not this; fatal start-up errors without a console).

    checksnap.py SHARE --kick ks13|ks31 [--results DIR]

SHARE is the emulator's Work: folder. Reads SHARE/os/out/sn-*.txt and *.log (what the boot disk wrote), the archives and
trees below SHARE/os/sn. LhA is a stand-in (tools/fakelha.c) that writes the arguments it got and a list of the drawer it ran in,
so the checks can see how it was called. Exit status 1 if anything failed.
"""
import argparse
import datetime
import json
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from checksync import read, tree, sha_file, host_tree   # noqa: E402

fails = 0


def check(ok, what, detail=''):
    global fails
    print(('PASS ' if ok else 'FAIL ') + what + ((' -- ' + detail) if detail and not ok else ''))
    if not ok:
        fails += 1
    return ok


def info(msg):
    print('INFO ' + msg)


class C:
    pass


c = C()


def out(name):
    return read(os.path.join(c.out, 'sn-%s.txt' % name))


def logfile(name):
    return read(os.path.join(c.out, 'sn-%s.log' % name)) or ''


def tr(name):
    return tree(read(os.path.join(c.out, 'sn-tree-%s.txt' % name)))


def status(name):
    t = out(name)
    if t is None:
        return None
    n = re.search(r'Last run result (\d+), wakeups (\d+)', t)
    f = re.search(r'Files seen (\d+) copied (\d+) skipped (\d+) conflicts (\d+) errors (\d+), bytes (\d+)', t)
    if not (n and f):
        return None
    d = {'last': int(n.group(1))}
    d.update(zip(('seen', 'copied', 'skipped', 'conflicts', 'errors', 'bytes'), map(int, f.groups())))
    return d


def mem(name):
    m = read(os.path.join(c.out, 'sn-mem-%s.txt' % name))
    if not m:
        return None
    w = m.split()
    try:
        return {w[i]: int(w[i + 1]) for i in range(0, len(w) - 1, 2)}
    except ValueError:
        return None


def sn(*p):
    return os.path.join(c.root, 'sn', *p)


def archive(path):
    """a stand-in archive -> (args, set of entries) or None"""
    t = read(path)
    if t is None or not t.startswith('FAKELHA\n'):
        return None
    m = re.search(r'^ARGS (.*)$', t, re.M)
    return (m.group(1) if m else None, set(re.findall(r'^ENTRY (.*)$', t, re.M)))


def mirror_ok(tdir):
    """the target holds the whole `src` of the manifest, nothing else, no ~osync leftover"""
    bad = []
    files = host_tree(tdir)
    want = {k.lower(): v for k, v in c.man['sn']['src'].items()}
    for rel, v in want.items():
        got = files.get(rel)
        if got is None:
            bad.append('missing ' + rel)
        elif got[0] != v['size'] or got[1] != v['sha']:
            bad.append('bytes differ ' + rel)
    for rel in files:
        if rel not in want:
            bad.append('unexpected ' + rel)
    return bad


def leftovers():
    """no ~osyncsn temp or old archive anywhere below os/sn"""
    bad = []
    for dp, dn, fn in os.walk(sn()):
        for n in fn + dn:
            if 'osyncsn' in n.lower():
                bad.append(os.path.join(dp, n))
    return bad


def same_size_date(a, b):
    return a is not None and b is not None and a[:1] + a[2:3] == b[:1] + b[2:3]


def phase_rounds():
    ms = {r: mem('r%d-after' % r) for r in (1, 2, 3)}
    for r in (1, 2, 3):
        s = status('r%d-status' % r)
        check(s is not None and s['copied'] == 3 and s['errors'] == 0 and s['last'] == 0,
              'round %d: NOW mirrored 3 files and the snapshot ended well (last result 0)' % r, str(s))
        lg = logfile('m-r%d' % r)
        check(re.search(r'SNAPSHOT Work:os/sn/arch/m-r%d\.lha \(\d+ bytes\)' % r, lg) is not None,
              'round %d: the log names the archive and its size' % r, lg[-300:])
        a = archive(sn('arch', 'm-r%d.lha' % r))
        check(a is not None and a[0] == '-r|a|Work:os/sn/arch/~osyncsn.lha|#?' and a[1] == {'a.txt', 'sub', 'c.bin'},
              'round %d: LhA was called as "-r a <temp archive> #?" inside the target drawer (it saw a.txt, sub, c.bin)' % r, str(a))
        check('~osyncsn.lha' not in (read(os.path.join(c.out, 'sn-tree-r%d-arch.txt' % r)) or ''),
              'round %d: no temporary archive left' % r)
        check(not mirror_ok(sn('tm', 'r%d' % r)), 'round %d: the mirror is right' % r, '; '.join(mirror_ok(sn('tm', 'r%d' % r))[:4]))
        check('STOP done' in (out('r%d-stop' % r) or ''), 'round %d: STOP answered' % r)
    info('AvailMem after STOP: round 1 %s, round 2 %s, round 3 %s' % (ms[1], ms[2], ms[3]))
    if ms[2] and ms[3]:
        check(ms[2] == ms[3], 'memory: AvailMem after STOP is the same after round 2 and round 3 (a daemon start, a snapshot through Execute, a STOP: no leak)',
              '%s vs %s' % (ms[2], ms[3]))
    else:
        check(False, 'memory dumps present')
    if ms[1] and ms[2]:
        info('change from round 1 (warm-up) to round 2: %s' % {k: ms[2][k] - ms[1][k] for k in ms[1]})


def phase_fixed():
    t1, t2, t3 = tr('fixed-1'), tr('fixed-2'), tr('fixed-3')
    f1, f2, f3 = t1.get('fixed.lha'), t2.get('fixed.lha'), t3.get('fixed.lha')
    check(f1 is not None and int(f1[0]) > 0, 'fixed name: the first run made fixed.lha', str(t1))
    a = archive(os.path.join(c.out, '..', 'sn', 'c1', 'fixed.lha'))
    check(a is not None and a[1] == {'a.txt', 'sub', 'c.bin'}, 'fixed name: the archive of the first run holds the target (a.txt sub c.bin)', str(a))
    check(f2 is not None and f1 == f2, 'fixed name: a run that changed nothing leaves the archive alone (same size, date)', '%s vs %s' % (f1, f2))
    check('SNAPSHOT skipped: the run changed nothing' in logfile('fixed'), 'fixed name: the skip is logged')
    check(f3 is not None and f1 is not None and f3 != f1, 'fixed name: after a new file the archive is made again', '%s vs %s' % (f1, f3))
    a = archive(os.path.join(c.out, '..', 'sn', 'c3', 'fixed.lha'))
    check(a is not None and 'new.txt' in a[1], 'fixed name: the new archive holds the new file', str(a))
    check(not [k for k in list(t1) + list(t2) + list(t3) if 'osyncsn' in k], 'fixed name: no temporary or old archive left at any step')
    s = status('fixed-status')
    check(s is not None and s['last'] == 0, 'fixed name: last result 0', str(s))
    check('SNAPSHOT Work:os/sn/arch/fixed.lha' in logfile('fixed'), 'fixed name: logged')


def phase_dated():
    names = lambda t: sorted(k for k in t if k.startswith('dated'))
    t1, t2, t3 = tr('dated-1'), tr('dated-2'), tr('dated-3')
    n1, n2, n3 = names(t1), names(t2), names(t3)
    pat = re.compile(r'^dated-(\d{4})(\d\d)(\d\d)-(\d\d)(\d\d)\.lha$')
    check(len(n1) == 1 and pat.match(n1[0]) is not None, 'dated: the first run made one dated-YYYYMMDD-HHMM.lha', str(n1))
    if n1 and pat.match(n1[0]):
        y, m, d = (int(x) for x in pat.match(n1[0]).groups()[:3])
        today = datetime.date.today()
        check(abs((datetime.date(y, m, d) - today).days) <= 1, 'dated: the date in the name is today (the emulator clock)', n1[0])
    check(n2 == n1, 'dated: a run that changed nothing makes no new archive', str(n2))
    check(len(n3) == 2 and n3[0] == n1[0] and n3[1] != n1[0], 'dated: a change a minute later makes a second, differently named archive', str(n3))
    check('dated.lha' not in t3, 'dated: no undated archive')
    check(not [k for k in list(t1) + list(t2) + list(t3) if 'osyncsn' in k], 'dated: no temporary archive left')


def phase_nolha():
    s = status('nolha-status')
    lg = logfile('nolha')
    check('SNAPSHOT SKIPPED: LhA not found (Work:os/sn/bin/nolha)' in lg, 'no LhA: logged with the path that was looked for', lg[-300:])
    check(s is not None and s['last'] == 5 and s['copied'] == 3 and s['errors'] == 0,
          'no LhA: the mirror is done (3 copied) and the status says 5 (a warning), the daemon answers', str(s))
    check(not mirror_ok(sn('tnolha')), 'no LhA: the mirror is right', '; '.join(mirror_ok(sn('tnolha'))[:4]))
    check(not os.path.exists(sn('arch', 'nolha.lha')), 'no LhA: no archive made')
    check('STOP done' in (out('nolha-stop') or ''), 'no LhA: STOP still answered')


def phase_fail():
    s = status('fail-status')
    lg = logfile('fail')
    check('SNAPSHOT FAILED' in lg and 'old archive is untouched' in lg, 'failing LhA: logged as FAILED, old archive untouched', lg[-300:])
    check(s is not None and s['last'] == 10 and s['copied'] == 3, 'failing LhA: the mirror is done, the status says 10', str(s))
    p = sn('arch', 'failplant.lha')
    plant = c.man['sn']['plants']['failplant.lha']
    check(os.path.exists(p) and os.path.getsize(p) == plant['size'] and sha_file(p) == plant['sha'] and int(os.path.getmtime(p)) == plant['mtime'],
          'failing LhA: the earlier archive is byte- and date-identical (the half archive was thrown away)')
    check(not [k for k in tr('fail-arch') if 'osyncsn' in k], 'failing LhA: no half archive left')


def phase_stop():
    lg = logfile('stop')
    check('SNAPSHOT ABANDONED' in lg, 'STOP while LhA runs: the new archive is abandoned and logged', lg[-300:])
    check('STOP done' in (out('stop-stop') or ''), 'STOP while LhA runs: STOP is answered (when LhA has finished)', (out('stop-stop') or '')[:100])
    check('not running' in (out('stop-status') or ''), 'STOP while LhA runs: the daemon is gone afterwards')
    p = sn('arch', 'stopplant.lha')
    plant = c.man['sn']['plants']['stopplant.lha']
    check(os.path.exists(p) and sha_file(p) == plant['sha'] and int(os.path.getmtime(p)) == plant['mtime'],
          'STOP while LhA runs: the earlier archive is untouched')
    check(not [k for k in tr('stop-arch') if 'osyncsn' in k], 'STOP while LhA runs: no new or half archive left')
    check('SNAPSHOT Work:' not in lg, 'STOP while LhA runs: no archive was reported')


def phase_default():
    s = status('dflt-status')
    a = archive(sn('arch', 'default.lha'))
    check(a is not None and a[0] is not None and a[0].startswith('-r|a|'), 'default: without LHA the program is C:LhA (the stand-in on the boot disk ran)', str(a))
    check(s is not None and s['last'] == 0, 'default: last result 0', str(s))


def phase_foreground():
    t = out('fg-now') or ''
    check('SNAPSHOT Work:os/sn/arch/fg.lha' in t, 'foreground NOW (no daemon): the snapshot is made and printed', t[-300:])
    check(archive(sn('arch', 'fg.lha')) is not None, 'foreground NOW: fg.lha exists')
    t = out('dry') or ''
    check('SNAPSHOT' not in t and not os.path.exists(sn('arch', 'dry.lha')) and not os.listdir(sn('tdry')),
          'DRY never makes a snapshot and never touches the target', t[-200:])
    t = out('in-dry') or ''
    check('PREFS line 2: SNAPSHOT archive is inside the job' in t, 'an archive inside the TARGET is refused when the prefs are read, with its line number', t[:300])
    t = out('in2-now') or ''
    check('SNAPSHOT FAILED: the archive drawer is inside the target' in t,
          'an archive that gets past the text check ("arch//tin2") is refused by comparing locks', t[-300:])
    check(not os.path.exists(sn('tin2', 'x.lha')) and not os.path.exists(sn('arch', 'x.lha')), 'inside the target: nothing was written')


def phase_wb():
    for k in ('A', 'B'):
        check('reply received' in (out('wbstart' + k) or ''), 'Workbench start %s: wbstart ran the program and got its reply' % k, (out('wbstart' + k) or '')[:100])
    t = read(os.path.join(c.root, 'sn', 'ramlog', 'OasisSync.log')) or ''
    check('cannot open the prefs file Work:os/sn/nofile.prefs' in t,
          'Workbench start, prefs file missing: the reason is in RAM:OasisSync.log (no console to print it on)', t[:300])
    lg = logfile('wbb')
    check('PREFS line 3: unknown keyword FROBNICATE' in lg and 'no valid JOB line' in lg,
          'Workbench start, no valid JOB: the prefs problem and the fatal reason are in the LOG file of the prefs', lg[:400])
    check(len(re.findall(r'no valid JOB line', lg)) == 1 and len(re.findall(r'PREFS line 3', lg)) == 1,
          'Workbench start: each line is in the log once (no duplicates)', lg[:400])
    check(re.match(r'\d\d:\d\d:\d\d ', lg) is not None, 'Workbench start: the lines are time-stamped like every log line')


def phase_source():
    now = host_tree(sn('src'))
    want = {k.lower(): v for k, v in c.man['sn']['src'].items()}
    bad = [k for k, v in want.items() if k not in now or now[k][:2] != (v['size'], v['sha']) or now[k][2] != v['mtime']]
    check(not bad and set(now) == set(want), 'T04 the source (sn/src) is byte- and date-identical after the whole suite', str(bad))
    a = tr('src-before')
    b = tr('src-after')
    check(a and a == b, 'T04 the Amiga-side dump of the source is identical before and after (sizes, protection, dates)')
    check(not leftovers(), 'no ~osyncsn temporary or old archive anywhere', str(leftovers()))
    for d in ('srcmodA', 'srcmodB'):
        files = host_tree(sn(d))
        check(set(files) == {'a.txt', 'c.bin', 'sub/b.txt', 'new.txt'}, '%s: only the file the boot disk added is new' % d, str(sorted(files)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('share')
    ap.add_argument('--kick', default='ks13')
    ap.add_argument('--results')
    a = ap.parse_args()
    c.root = os.path.join(a.share, 'os')
    c.out = os.path.join(c.root, 'out')
    c.man = json.load(open(os.path.join(c.root, 'manifest.json')))
    print('== OasisSync snapshot checks, %s' % a.kick)
    check(read(os.path.join(c.out, 'start.txt')) is not None, 'boot disk started')
    check(read(os.path.join(c.out, 'done.txt')) is not None, 'test script ran to the end')
    phase_rounds()
    phase_fixed()
    phase_dated()
    phase_nolha()
    phase_fail()
    phase_stop()
    phase_default()
    phase_foreground()
    phase_wb()
    phase_source()
    if a.results:
        os.makedirs(a.results, exist_ok=True)
        for n in sorted(os.listdir(c.out)):
            if n.endswith('.txt') or n.endswith('.log'):
                shutil.copy(os.path.join(c.out, n), os.path.join(a.results, n))
    print('ALL PASSED' if not fails else '%d FAILED' % fails)
    sys.exit(1 if fails else 0)


if __name__ == '__main__':
    main()
