#!/usr/bin/env python3
"""Check the results of `testsync.sh ks13|ks31 --suite daemon` on the PC (SPEC section 11: T15 T16 T17 T18 T19
T20, the M3 daemon).

    checkdaemon.py SHARE --kick ks13|ks31 [--rounds N] [--results DIR]
    checkdaemon.py --selftest

SHARE is the emulator's Work: folder. Reads SHARE/os/out/dm-*.txt (what the boot disk wrote: the output of
every control command, Oasis's CMD TREE and CMD MEM dumps, the daemon's log files) and the trees below
SHARE/os/dm. What each phase must show is written next to its checks. Exit status 1 if anything failed.
"""
import argparse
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
    return read(os.path.join(c.out, 'dm-%s.txt' % name))


def status(name):
    """the three STATUS lines -> dict, or None when the answer is "not running" """
    t = out(name)
    if t is None:
        return None
    m = re.search(r'OasisSync (\S+): (\w+) \(protocol (\d+), job (.*)\)', t)
    n = re.search(r'Last run result (\d+), wakeups (\d+)', t)
    f = re.search(r'Files seen (\d+) copied (\d+) skipped (\d+) conflicts (\d+) errors (\d+), bytes (\d+)', t)
    if not (m and n and f):
        return None
    d = {'version': m.group(1), 'state': m.group(2), 'protocol': int(m.group(3)), 'job': m.group(4)}
    d.update(last=int(n.group(1)), wakeups=int(n.group(2)))
    d.update(zip(('seen', 'copied', 'skipped', 'conflicts', 'errors', 'bytes'), map(int, f.groups())))
    return d


def mem(name):
    m = read(os.path.join(c.out, 'dm-mem-%s.txt' % name))
    if not m:
        return None
    w = m.split()
    try:
        return {w[i]: int(w[i + 1]) for i in range(0, len(w) - 1, 2)}
    except ValueError:
        return None


def logfile(name):
    return read(os.path.join(c.out, 'dm-%s.log' % name)) or ''


def seconds(line):
    m = re.match(r'(\d\d):(\d\d):(\d\d) ', line)
    return int(m.group(1)) * 3600 + int(m.group(2)) * 60 + int(m.group(3)) if m else None


def same_as_source(tdir, srcname, skip=(), plants=()):
    """every file of manifest dm/<srcname> except `skip` is below tdir with its bytes and date; nothing else is
    there except `plants`; no ~osync leftover. Returns a list of problems."""
    bad = []
    files = host_tree(tdir)
    want = {k.lower(): v for k, v in c.man['dm'][srcname].items() if k not in skip}
    for rel, v in want.items():
        got = files.get(rel)
        if got is None:
            bad.append('missing ' + rel)
        elif got[0] != v['size'] or got[1] != v['sha']:
            bad.append('bytes differ ' + rel)
        elif got[2] != v['mtime']:
            bad.append('date differs %s (%d != %d)' % (rel, got[2], v['mtime']))
    for rel in files:
        if rel not in want and rel not in plants:
            bad.append('unexpected ' + rel)
        if 'osync' in rel:
            bad.append('leftover ' + rel)
    return bad


def phase_lifecycle(r):
    R = 'r%d' % r
    tag = 'r%d' % r
    s1, s2, s3, s4 = status(R + '-status1'), status(R + '-status2'), status(R + '-status3'), status(R + '-status4')
    check(s1 is not None and s1['state'] == 'idle' and s1['wakeups'] == 0 and s1['seen'] == 0 and s1['protocol'] == 1 and
          s1['version'] == '1.0', tag + ' T16 START then STATUS: idle, protocol 1, version 1.0, no wakeups, nothing seen', str(s1))
    t = out(R + '-start2') or ''
    check('already running' in t, tag + ' T17 a second START is refused ("already running")', t[:80])
    t = out(R + '-now') or ''
    check('NOW done' in t, tag + ' T16 NOW is answered at once', t[:80])
    check(s2 is not None and s2['state'] == 'idle' and s2['seen'] == 7 and s2['copied'] == 7 and s2['skipped'] == 0 and
          s2['conflicts'] == 0 and s2['errors'] == 0 and s2['last'] == 0 and s2['job'] == 'Beta' and s2['bytes'] > 0,
          tag + ' NOW ran both jobs: 7 files seen and copied, no error, last result 0, last job Beta', str(s2))
    check(s3 is not None and s3['seen'] == 11 and s3['copied'] == 7 and s3['skipped'] == 4 and s3['job'] == 'Alpha' and
          s3['errors'] == 0, tag + ' NOW Alpha again: 4 files seen and skipped (idempotent), job name taken', str(s3))
    check('PAUSE done' in (out(R + '-pause') or '') and s4 is not None and s4['state'] == 'paused',
          tag + ' PAUSE: state paused', str(s4))
    t = out(R + '-nowp') or ''
    check('refused' in t and 'NOW done' not in t, tag + ' NOW while paused is refused', t[:100])
    check('RESUME done' in (out(R + '-resume') or ''), tag + ' RESUME answered')
    check('ABORT done' in (out(R + '-abort') or ''), tag + ' ABORT with nothing running is answered')
    check('STOP done' in (out(R + '-stop') or ''), tag + ' STOP answered (after the daemon released everything)')
    t = out(R + '-status5') or ''
    check('not running' in t, tag + ' after STOP there is no OasisSync.port', t[:80])
    # the mirror: every file of the source (minus EXCLUDE) with bytes and date; the extra file pruned, the excluded one kept
    base = os.path.join(c.root, 'dm', R)
    bad = same_as_source(os.path.join(base, 'alpha'), 'src', skip=('c.tmp', 'sub/e.tmp', 'skipdir/f.txt'))
    check(not bad, tag + ' Alpha mirror: 4 files equal to the source (bytes and dates); #?.tmp and the skipdir drawer excluded',
          '; '.join(bad[:5]))
    bad = same_as_source(os.path.join(base, 'beta'), 'src2', skip=('leave.tmp',), plants=('keep.tmp',))
    ft = host_tree(os.path.join(base, 'beta'))
    check(not bad and 'old.txt' not in ft and 'keep.tmp' in ft and ft['keep.tmp'][1] == c.man['dm']['plants']['keep.tmp']['sha'],
          tag + ' Beta mirror: 3 files equal, old.txt pruned, the excluded keep.tmp survives the prune, leave.tmp not copied',
          '; '.join(bad[:5]) + ' ' + str(sorted(ft)))
    check(not os.path.exists(os.path.join(base, 'alpha', 'skipdir')), tag + ' the excluded drawer was not created')
    # the log
    lg = logfile(R)
    lines = lg.splitlines()
    check(bool(lines) and all(seconds(x) is not None for x in lines), tag + ' every log line is time-stamped HH:MM:SS',
          str([x for x in lines if seconds(x) is None][:2]))
    need = ['START OasisSync 1.0 priority -5', 'SETUP 2 job(s) from Work:os/dm/prefs/a-%s.prefs' % R, 'COMMAND NOW',
            'JOB Alpha Work:os/dm/src -> Work:os/dm/%s/alpha' % R, 'COPY a.txt', 'COPY deep/x/y/g.txt', 'JOB Beta',
            'PRUNE old.txt', 'COMMAND PAUSE', 'COMMAND STOP', 'STOP the daemon ends']
    miss = [n for n in need if n not in lg]
    check(not miss, tag + ' log has the start, setup, commands, jobs, copies, prune and stop lines', str(miss))
    check('COPY c.tmp' not in lg and 'skipdir' not in lg.replace('EXCLUDE skipdir', ''), tag + ' excluded names never appear in the log')
    check(lines and 'STOP the daemon ends' in lines[-1], tag + ' the last log line is the stop', lines[-1:] and lines[-1])
    check(not [x for x in lines if 'STATUS' in x], tag + ' a STATUS poll is not logged')
    dump = read(os.path.join(c.out, 'dm-tree-%s-targets.txt' % R)) or ''
    check('a.txt' in dump and 'osync' not in dump, tag + ' no ~osync file on the Amiga side after the run (dump of the targets)')


def phase_ipc():
    def ipc(n):
        return read(os.path.join(c.out, 'dm-ipc-%s.txt' % n)) or ''
    check('result 0' in ipc('stat') and 'STATE 0' in ipc('stat'), 'T16 STATUS through a raw message: result 0, state idle', ipc('stat')[:80])
    check('IPC 1 2 result 0' in ipc('abort'), 'T16 ABORT answered', ipc('abort')[:80])
    check('IPC 1 99 result 1' in ipc('badop'), 'T16 an unknown opcode (99) is answered with result 1, not ignored', ipc('badop')[:80])
    check('IPC 1 0 result 1' in ipc('zero'), 'T16 opcode 0 is answered with result 1', ipc('zero')[:80])
    check('IPC 7 3 result 1' in ipc('badproto'), 'T16 an unknown protocol version (7) is answered with result 1', ipc('badproto')[:80])
    check('IPC 0 3 result 1' in ipc('noproto'), 'T16 protocol 0 is answered with result 1', ipc('noproto')[:80])
    check('IPC 1 1 result 3' in ipc('nojob'), 'T16 NOW with an unknown job name is answered with result 3', ipc('nojob')[:80])
    check('repeated 40 answered 40' in ipc('rep'), 'T16 40 messages in a row all answered, the reply port releases its signal bit each time',
          ipc('rep')[:100])


# T19 leak rule (SPEC 8, DEVELOPMENT "ten rounds"): free memory after STOP, per round. Round 1 is the warm-up (first use of
# the handler, 24 bytes of FAST RAM). From round 2 on the series may take ONE step of exactly ONEOFF_STEP bytes (one 512 byte
# file-system buffer of KS3.1, which is the OS's and not ours) and must otherwise be flat. Chip memory never moves at all.
ONEOFF_STEP = 512


def leak_verdict(series):
    """series = AvailMem after STOP for rounds 1..N (round 1 = warm-up, skipped). -> (ok, what)"""
    s = series[1:]
    steps = [(i + 2, s[i + 1] - s[i]) for i in range(len(s) - 1) if s[i + 1] != s[i]]
    if not steps:
        return True, 'flat from round 2 to round %d' % len(series)
    if len(steps) == 1 and abs(steps[0][1]) == ONEOFF_STEP:
        return True, 'one bounded step of %+d bytes into round %d, flat before and after' % (steps[0][1], steps[0][0])
    return False, 'steps (round, bytes): %s' % steps


def phase_memory():
    n = c.rounds
    ms = {r: (mem('r%d-running' % r), mem('r%d-after' % r)) for r in range(1, n + 1)}
    base = mem('base')
    for r in range(1, n + 1):
        info('AvailMem round %d: daemon running %s, after STOP %s' % (r, ms[r][0], ms[r][1]))
    info('AvailMem before the first start: %s' % base)
    if n >= 3 and all(ms[r][1] for r in range(1, n + 1)):
        for k in ('chip', 'fast', 'total'):
            ser = [ms[r][1][k] for r in range(1, n + 1)]
            ok, what = leak_verdict(ser)
            if k == 'chip':
                ok = len(set(ser[1:])) == 1
                what = 'chip memory is flat from round 2' if ok else 'chip memory moved: %s' % ser
            check(ok, 'T19 %s after STOP over %d rounds: %s (round 1 is the warm-up; one 512 byte step at most, no growth)' % (
                k.upper(), n, what), str(ser))
            if k == 'total':
                info('AvailMem total after STOP, per round: %s' % ser)
    else:
        check(False, 'T19 memory dumps present')
    if ms[1][1] and ms[2][1]:
        d = {k: ms[2][1][k] - ms[1][1][k] for k in ms[1][1]}
        info('AvailMem change from round 1 to round 2 after STOP (first-use cost, warm-up round): %s' % d)
    if all(ms[n]):
        d = {k: ms[n][1][k] - ms[n][0][k] for k in ms[n][1]}
        info('resident while the daemon idles (AvailMem after STOP minus while running, round %d): %s' % (n, d))
        c.resident = d
    # the "running" reading (daemon idling) gets the same rule: a one-off 512 byte step can land in it one round later than in the
    # "after STOP" reading (the buffer is taken during a round), so the resident size is not compared round by round
    if all(ms[r][0] for r in range(1, n + 1)) and n >= 3:
        ser = [ms[r][0]['total'] for r in range(1, n + 1)]
        ok, what = leak_verdict(ser)
        check(ok, 'T19 AvailMem with the daemon idling over %d rounds: %s' % (n, what), str(ser))
        info('AvailMem total while the daemon idles, per round: %s' % ser)


def phase_bad():
    t = out('bad-dry') or ''
    want = ['PREFS line 2: unknown keyword FROBNICATE', 'PREFS line 3: EVERY needs a number', 'PREFS line 4: JOB has no TARGET',
            'PREFS line 5: BUFFER needs', 'PREFS line 7: EXCLUDE needs a JOB above it', 'JOB Good', 'WOULD COPY b1.txt',
            'WOULD COPY leave.tmp']
    miss = [w for w in want if w not in t]
    check(not miss, 'T15 DRY with a bad prefs file: every problem reported with its line number, the good job still planned', str(miss) + '\n' + t[:400])
    check(len(re.findall(r'^PREFS line', t, re.M)) == 5, 'T15 exactly five problems reported')
    t = out('bad-none') or ''
    check('no valid JOB line' in t, 'T15 a prefs file without a valid JOB: START says so and does not start', t[:100])
    t = out('bad-missing') or ''
    check('cannot open the prefs file' in t, 'T15 a missing prefs file: START says so and does not start', t[:100])
    lg = logfile('bad')
    lines = [x[9:] for x in lg.splitlines()]
    pl = [x for x in lines if x.startswith('PREFS line')]
    check(len(pl) == 5 and 'PREFS line 2: unknown keyword FROBNICATE' in lg and 'PREFS line 7: EXCLUDE needs a JOB above it' in lg,
          'T15 the daemon logs the same five problems after START', str(pl))
    check(any('buffer 32 KB' in x for x in lines) and any('job Good' in x and 'every 0 min' in x for x in lines),
          'T15 defaults used: BUFFER stays 32, the job with a bad EVERY is on request only', str(lines[:6]))
    check('NOW done' in (out('bad-now') or ''), 'T15 NOW works on the one good job')
    bad = same_as_source(os.path.join(c.root, 'dm', 'rbad', 'good'), 'src2')
    check(not bad, 'T15 the good job mirrored all four files (the misplaced EXCLUDE did not apply)', '; '.join(bad[:4]))
    check('STOP done' in (out('bad-stop') or ''), 'T15 STOP answered')


def phase_reload():
    t = lambda n: out('rl-' + n) or ''
    check('NOW done' in t('now1'), 'RELOAD phase: NOW One accepted')
    check('no job called Two' in t('now2'), 'RELOAD phase: NOW Two before the reload: no such job')
    check('RELOAD done' in t('reload'), 'RELOAD of a changed prefs file accepted', t('reload')[:100])
    check('NOW done' in t('now3'), 'RELOAD phase: NOW Two works after the reload')
    s = status('rl-status')
    check(s is not None and s['job'] == 'Two' and s['seen'] == 8 and s['copied'] == 8 and s['errors'] == 0,
          'RELOAD phase: both jobs ran (4 + 4 files), last job Two', str(s))
    check('no job called One' in t('now4'), 'RELOAD phase: One is gone after the reload')
    check('no valid job' in t('reload2') or 'cannot be read' in t('reload2'), 'RELOAD of a file with no job is refused, the old setup stays', t('reload2')[:120])
    check('NOW done' in t('now5'), 'RELOAD phase: NOW Two still works after the refused reload')
    for d, nm in (('one', 'One'), ('two', 'Two')):
        bad = same_as_source(os.path.join(c.root, 'dm', 'rrl', d), 'src2')
        check(not bad, 'RELOAD phase: job %s mirrored the four files of src2' % nm, '; '.join(bad[:4]))
    check('STOP done' in t('stop'), 'RELOAD phase: STOP answered')


def phase_idle():
    b = re.search(r'SPIN (\d+) (\d+)', out('spin-base') or '')
    i = re.search(r'SPIN (\d+) (\d+)', out('spin-idle') or '')
    check(bool(b and i), 'T18 both spin runs reported')
    if b and i:
        rb = int(b.group(1)) / int(b.group(2))
        ri = int(i.group(1)) / int(i.group(2))
        info('spin counts per tick: without the daemon %.2f (%s ticks), with the idle daemon %.2f (%s ticks)' % (rb, b.group(2), ri, i.group(2)))
        check(ri >= rb * 0.99, 'T18 the daemon idling costs under 1 percent of the CPU at priority below it (rate %.4f of baseline)' % (ri / rb))
        c.idle_ratio = ri / rb
    ts = [l.split(None, 3) for l in (out('tstate') or '').splitlines() if l.startswith('TASK')]
    d = [x for x in ts if x[2] == '-5']
    check(len(d) == 1 and d[0][1] == 'WAIT', 'T18 the daemon (priority -5) is in the TaskWait list, not ready or running', str(ts))
    s = status('idle-status')
    check(s is not None and s['wakeups'] == 2 and s['seen'] == 0 and s['state'] == 'idle',
          'T18 after about 128 s idle exactly 2 timer wakeups (60 s each), nothing run', str(s))
    check('STOP done' in (out('idle-stop') or ''), 'T18 STOP answered')


def phase_sched():
    s = status('sched-status')
    check(s is not None and s['wakeups'] == 2 and s['seen'] == 6 and s['copied'] == 3 and s['skipped'] == 3 and s['errors'] == 0,
          'schedule: EVERY 1 fired by itself at wakeups 1 and 2 (3 copied, then 3 skipped)', str(s))
    lg = logfile('sched')
    lines = lg.splitlines()
    st = [seconds(x) for x in lines if 'START OasisSync' in x]
    jb = [seconds(x) for x in lines if ' JOB Tick ' in x]
    check(len(st) == 1 and len(jb) == 2, 'schedule: one start and two scheduled runs in the log', str(lines[:8]))
    if len(st) == 1 and len(jb) == 2:
        d1, d2 = (jb[0] - st[0]) % 86400, (jb[1] - jb[0]) % 86400
        info('schedule: first run %d s after the start, second %d s after the first' % (d1, d2))
        check(55 <= d1 <= 66, 'schedule: the first run came 60 s after the start (within 55..66 s)', str(d1))
        check(57 <= d2 <= 63, 'schedule: the second run came 60 s after the first (within 57..63 s)', str(d2))
    check(any('Seen 3 copied 0 replaced 0 skipped 3' in x for x in lines), 'schedule: the second run copied nothing (idempotent)')
    bad = same_as_source(os.path.join(c.root, 'dm', 'rsched', 't'), 'src2', skip=('leave.tmp',))
    check(not bad, 'schedule: the target equals src2 without the excluded leave.tmp', '; '.join(bad[:4]))
    check('STOP done' in (out('sched-stop') or ''), 'schedule: STOP answered')


def phase_big():
    lg = logfile('big')
    check('ABORTED' in lg, 'T09/T16 STOP in the middle of a copy aborted the run (ABORTED in the log)', lg[-400:])
    check(lg.count('START OasisSync') == 2 and lg.count('STOP the daemon ends') == 2,
          'STOP removed the port and the daemon: a second START ran as a new daemon (two starts, two clean stops)')
    check('STOP done' in (out('big-stop') or ''), 'STOP during a copy answered')
    cut = tree(read(os.path.join(c.out, 'dm-tree-big-cut.txt')))
    big = {k: v for k, v in cut.items() if k.startswith('big/') and not k.endswith('/')}
    check(not [k for k in cut if 'osync' in k], 'STOP in the middle of a copy left no ~osync.tmp', str(sorted(cut)))
    check(all(v[0] == '4194304' for v in big.values()) and len(big) < 6,
          'STOP in the middle of a copy: only complete files are there (%d of 6), no partial file' % len(big), str(big))
    info('files complete when STOP landed: %d of 6' % len(big))
    done = tree(read(os.path.join(c.out, 'dm-tree-big-done.txt')))
    files = {k: v for k, v in done.items() if k.startswith('big/g')}
    check(len(files) == 6 and all(v[0] == '4194304' for v in files.values()) and not [k for k in done if 'osync' in k],
          'the retry finished the mirror: 6 complete files, no ~osync', str(sorted(done)))
    s = status('big2-status')
    check(s is not None and s['last'] == 0 and s['errors'] == 0 and s['state'] == 'idle', 'the retry ended with result 0 and no error', str(s))
    ft = host_tree(os.path.join(c.root, 'dm', 'rbig', 'big'))
    bad = [k for k, v in c.man['dm']['srcbig'].items() if ft.get(k.lower()) != (v['size'], v['sha'], v['mtime'])]
    check(not bad, 'the retry: bytes and dates of both files equal the source', str(bad))


def phase_trim():
    p = os.path.join(c.root, 'dm', 'trim', 'trim.log')
    t = read(p) or ''
    lines = t.splitlines()
    check(0 < len(t) < 65536 + 2048, 'log cap: the 74,800 byte log was trimmed to under 64 KB (now %d bytes)' % len(t))
    check(all(seconds(x) is not None for x in lines), 'log cap: every line complete and time-stamped (the cut is at a line start)',
          str([x for x in lines if seconds(x) is None][:2]))
    check('filler line 00000' not in t and 'filler line 01099' in t, 'log cap: the oldest lines went, the newest filler line stayed')
    m = re.match(r'^00:00:00 filler line (\d{5}) x{40}$', lines[0] if lines else '')
    check(m is not None and 300 < int(m.group(1)) < 1100,
          'log cap: the log now starts with a whole planted line from the newer half (line %s)' % (m.group(1) if m else '?'))
    check('log trimmed' in t and 'JOB Trim' in t and 'STOP the daemon ends' in t, 'log cap: trim note, the new run and the stop are appended')
    check(0 <= t.find("log trimmed") < t.find("JOB Trim"), 'log cap: the trim happened before the run was logged')
    bad = same_as_source(os.path.join(c.root, 'dm', 'rtrim', 't'), 'src2')
    check(not bad, 'log cap: the run itself mirrored src2', '; '.join(bad[:4]))


def phase_wb():
    info("wbstart said: " + repr(out("wbstart")))
    s1, s2, s3 = status('wb-status'), status('wb-status2'), out('wb-after') or ''
    check(s1 is not None and s1['state'] == 'idle', 'T20 the daemon started the Workbench way (WBStartup message) answers STATUS', str(s1))
    check('NOW done' in (out('wb-now') or ''), 'T20 NOW accepted')
    check(s2 is not None and s2['seen'] == 4 and s2['copied'] == 4 and s2['errors'] == 0, 'T20 the job from the icon\'s PREFS tool type ran', str(s2))
    lg = logfile('wb')
    check('START OasisSync 1.0 priority -3' in lg, 'T20 the icon\'s PRIORITY=-3 tool type was used', lg[:200])
    check('SETUP 1 job(s) from Work:os/dm/prefs/wb.prefs' in lg, 'T20 the icon\'s PREFS= tool type named the prefs file')
    check('STOP done' in (out('wb-stop') or '') and 'not running' in s3, 'T20 STOP answered, the port is gone')
    ts = [l for l in (out('tstate-wb-after') or '').splitlines() if l.startswith('TASK')]
    check(bool(ts) and not [l for l in ts if 'OasisSyncWB' in l or ' -3 ' in l],
          'T20 the Workbench-started process and the helper that waited for its reply are gone (the daemon replied to WBStartup)', str(ts))
    bad = same_as_source(os.path.join(c.root, 'dm', 'rwb', 'w'), 'src2')
    check(not bad, 'T20 the mirror is right', '; '.join(bad[:4]))


def phase_fg():
    t = out('fg-dry') or ''
    check('JOB Alpha' in t and 'WOULD COPY a.txt' in t and 'JOB Beta' in t and 'WOULD PRUNE old.txt' in t and 'PREFS line' not in t,
          'foreground DRY (no daemon): both jobs reported, the prune planned, no problem', t[:300])
    before = tree(read(os.path.join(c.out, 'dm-tree-fg-before.txt')))
    check(sorted(k for k in before if '/' in k) == ['beta/keep.tmp', 'beta/old.txt'],
          'foreground DRY changed nothing on the target', str(sorted(before)))
    t = out('fg-now') or ''
    check('JOB Beta' in t and 'JOB Alpha' not in t and 'COPY b1.txt' in t and 'PRUNE old.txt' in t and 'Result 0' in t,
          'NOW Beta without a daemon runs that one job in the foreground (copy and prune), result 0', t[:300])
    bad = same_as_source(os.path.join(c.root, 'dm', 'rfg', 'beta'), 'src2', skip=('leave.tmp',), plants=('keep.tmp',))
    check(not bad and not os.listdir(os.path.join(c.root, 'dm', 'rfg', 'alpha')), 'the foreground run mirrored Beta and left Alpha alone', '; '.join(bad[:4]))


def phase_about():
    a, p = out('about') or '', out('palms') or ''
    names = [('Oasis', 'util/dir/oasisfm'), ('SysMon', 'util/moni/sysmon-dps'), ('Dowser', 'disk/salv/dowser'),
             ('Rubiksaver', 'util/blank/rubiksaver'), ('Saddle', 'demo/misc/saddle')]
    miss = [n for n, path in names if not re.search(r'^\s*%s\s+%s\b' % (n, re.escape(path)), a, re.M)]
    check('More from Desert Palms Software' in a and not miss, 'ABOUT: credits and the five "More from Desert Palms Software" entries with their Aminet paths', str(miss) + a[:200])
    check('OasisSync 1.0' in a and 'Paul Seibert' in a, 'ABOUT: version and author')
    check(max((len(x) for x in a.splitlines()), default=999) <= 78, 'ABOUT: no line over 78 columns', str(max((len(x) for x in a.splitlines()), default=0)))
    check('\\|/' in p and 'Thank you' in p and '~~~' in p, 'PALMS: an oasis with palm trees and a thank-you line', p[:200])
    check(max((len(x) for x in p.splitlines()), default=999) <= 78, 'PALMS: no line over 78 columns')
    u = out('usage') or ''
    check('Usage: OasisSync START' in u and 'ABOUT' in u, 'no argument: the usage text lists START and ABOUT')
    check('Usage: OasisSync START' in (out('badcmd') or ''), 'an unknown command prints the usage text')
    info('ABOUT %d bytes of output, PALMS %d bytes' % (len(a), len(p)))


def phase_source():
    for n in ('src', 'src2', 'src8'):
        b = tree(read(os.path.join(c.out, 'dm-tree-before-%s.txt' % n)))
        a = tree(read(os.path.join(c.out, 'dm-tree-after-%s.txt' % n)))
        check(bool(b) and a == b, 'T04 source %s unchanged on the Amiga side (size, protection, exact date) after every daemon test' % n)
    bad = []
    for name in ('src', 'src2'):
        ft = host_tree(os.path.join(c.root, 'dm', name))
        for rel, v in c.man['dm'][name].items():
            if ft.get(rel.lower()) != (v['size'], v['sha'], v['mtime']):
                bad.append(name + '/' + rel)
        extra = set(ft) - {k.lower() for k in c.man['dm'][name]}
        bad += ['extra ' + x for x in extra]
    check(not bad, 'T04 the daemon sources are byte- and date-identical to the fixture on the PC', str(bad[:5]))


def selftest():
    flat = [1000, 900, 900, 900, 900]
    cases = [('flat', flat, True), ('one 512 step down', [1000, 900, 900, 388, 388, 388], True),
             ('one 512 step up', [1000, 900, 1412, 1412], True), ('the M3/M4 three-round case', [795008, 794496, 794496][:3], True),
             ('leak 512 per round', [1000, 900, 388, -124, -636, -1148], False), ('leak 24 per round', [1000, 900, 876, 852, 828], False),
             ('leak 512 per second round', [1000, 900, 900, 388, 388, -124], False), ('step of 24 bytes', [1000, 900, 876, 876], False),
             ('step of 1024 bytes', [1000, 900, 900, -124], False), ('down then up again', [1000, 900, 388, 900], False)]
    bad = 0
    for name, ser, want in cases:
        ok, what = leak_verdict(ser)
        good = ok == want
        bad += not good
        print(('PASS ' if good else 'FAIL ') + 'selftest %s: verdict %s (%s)' % (name, 'green' if ok else 'RED', what))
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('share', nargs='?')
    ap.add_argument('--kick', default='ks13')
    ap.add_argument('--results')
    ap.add_argument('--rounds', type=int, default=3, help='START/STOP rounds in the run (default 3)')
    ap.add_argument('--selftest', action='store_true', help='prove the leak rule can fail, no results needed')
    a = ap.parse_args()
    if a.selftest:
        sys.exit(selftest())
    c.rounds = a.rounds
    c.root = os.path.join(a.share, 'os')
    c.out = os.path.join(c.root, 'out')
    c.man = json.load(open(os.path.join(c.root, 'manifest.json')))
    c.resident = None
    print('== OasisSync daemon checks, %s' % a.kick)
    check(read(os.path.join(c.out, 'start.txt')) is not None, 'boot disk started')
    check(read(os.path.join(c.out, 'done.txt')) is not None, 'test script ran to the end')
    for r in range(1, c.rounds + 1):
        phase_lifecycle(r)
    phase_ipc()
    phase_memory()
    phase_bad()
    phase_reload()
    phase_idle()
    phase_sched()
    phase_big()
    phase_trim()
    phase_wb()
    phase_fg()
    phase_about()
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
