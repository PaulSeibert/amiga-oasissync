#!/usr/bin/env python3
"""Make the OasisSync test fixture in the emulator's Work: folder (SPEC section 11).

    mkfixture.py SHARE [--perf] [--t19] [--icon FILE]

Creates SHARE/os/ with
    src/            the source tree: planted dates, every size class the engine must handle
    r1/ r2/         one target tree per test and round (round 2 is the "second run" memory check)
    out/            empty; the boot disk writes its results here
    manifest.json   what checksync.py checks: source files (size, sha256, mtime), planted target
                    states and the action the engine must take for every file of every test
--perf additionally makes SHARE/os/perf/src (a throughput set: one 1 MB file and 100 small ones)
and the empty targets SHARE/os/perf/a..d.

--t19 additionally makes SHARE/os/t19 (tiny trees for the AvailMem bisection of T19).

--snap additionally makes SHARE/os/sn (the snapshot suite of M4: sources, prefs files for every case, planted
archives, the three stand-ins for LhA are copied in by testsync.sh); the manifest gets an "sn" entry.

--daemon additionally makes SHARE/os/dm (the daemon suite of M3: two small source trees, the prefs files,
the empty or planted targets per round, a planted 70 KB log); the manifest gets a "dm" entry.
--rounds N (daemon suite only, default 3) makes the targets and prefs of N START/STOP rounds.

Dates are fixed so a kept date and a copied date are easy to tell apart. Comments and protection
bits cannot be planted from the PC: the boot disk sets them with FileNote and Protect, and the
Amiga-side TREE dumps are the reference for those.
"""
import hashlib
import json
import os
import random
import shutil
import sys
import time

BASE = int(time.mktime((2001, 2, 3, 4, 5, 6, 0, 0, -1)))
ROUNDS = (1, 2, 3)
TESTS = ('t01', 't03', 't05', 't06', 't10',
         't09a', 't09b', 't11', 't12a', 't12b', 't12c', 't12d', 't12e', 't13a', 't13b', 't14', 't19a')


def det(n, seed):
    """n pseudo-random bytes, the same on every call with the same seed"""
    r = random.Random(seed)
    return bytes(r.getrandbits(8) for _ in range(n))


def text(line, n):
    return (line * (n // len(line) + 1))[:n].encode('latin-1')


def sha(b):
    return hashlib.sha256(b).hexdigest()


def write(path, data, mtime):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)
    os.utime(path, (mtime, mtime))


def long_names():
    return {26: 'n' * 22 + '.txt', 27: 'n' * 23 + '.txt', 30: 'n' * 26 + '.txt',
            31: 'n' * 27 + '.txt', 40: 'n' * 36 + '.txt'}


def source_files(icon):
    """rel path -> bytes; the order sets the planted dates"""
    f = {}
    f['readme.txt'] = text('OasisSync test fixture.\n', 2000)
    f['big.bin'] = det(300 * 1024 + 123, 'big')
    f['empty.dat'] = b''
    f['buf32k.bin'] = det(32768, 'b0')
    f['buf32k-1.bin'] = det(32767, 'b1')
    f['buf32k+1.bin'] = det(32769, 'b2')
    f['buf64k.bin'] = det(65536, 'b3')
    f['tool'] = b'\x00\x00\x03\xf3' + det(5000, 'tool')
    f['tool.info'] = icon
    f['sub.info'] = icon
    f['with space.txt'] = text('a name with a space\n', 300)
    f['locked.txt'] = text('This file is protected from deletion.\n', 400)
    f['sub/a.txt'] = text('level one\n', 500)
    f['sub/deeper/b.txt'] = text('level two\n', 200)
    f['sub/deeper/c.bin'] = bytes(range(256)) * 40
    chain = 'd8'
    for d in 'abcdefgh':
        f[chain + '/f.txt'] = text('depth ' + chain + '\n', 100 + len(chain))
        chain += '/' + d
    f[chain + '/leaf.txt'] = text('the deepest file\n', 160)
    for n, nm in sorted(long_names().items()):
        f['names/' + nm] = text('name of %d characters\n' % n, 150 + n)
    f['reserved/~osync.tmp'] = text('a reserved name on the source is never copied\n', 80)
    f['reserved/normal.txt'] = text('beside a reserved name\n', 90)
    return f


# Names the engine must skip because the target (an Amiga file system) cannot hold them.
LONG = ['names/' + n for k, n in long_names().items() if k > 30]
RESERVED = ['reserved/~osync.tmp']


DM_SRC = {      # Alpha: EXCLUDE #?.tmp and the drawer skipdir leave 4 files
    'a.txt': ('text', 'alpha one\n', 1500), 'b.bin': ('det', 'dmb', 20000), 'c.tmp': ('text', 'excluded by pattern\n', 300),
    'sub/d.txt': ('text', 'level one\n', 800), 'sub/e.tmp': ('text', 'excluded in a drawer\n', 100),
    'skipdir/f.txt': ('text', 'in an excluded drawer\n', 200), 'deep/x/y/g.txt': ('text', 'deep\n', 400)}
DM_SRC2 = {     # Beta: PRUNE MAXPRUNE 50 on a target that holds an extra file and an excluded one
    'b1.txt': ('text', 'beta one\n', 1000), 'b2.bin': ('det', 'dmb2', 5000), 'sub/b3.txt': ('text', 'beta three\n', 600),
    'leave.tmp': ('text', 'excluded\n', 50)}
DM_EXCL = ('c.tmp', 'sub/e.tmp', 'skipdir/f.txt', 'leave.tmp')


DM_ROUNDS = 3


def dm_fixture(root, man):
    """SHARE/os/dm: sources, prefs, targets (see tools/checkdaemon.py for what is expected of them)"""
    dm = os.path.join(root, 'dm')
    man['dm'] = {'src': {}, 'src2': {}, 'plants': {}}
    n = 0
    for name, tree in (('src', DM_SRC), ('src2', DM_SRC2)):
        for rel, (kind, a, size) in tree.items():
            data = text(a, size) if kind == 'text' else det(size, a)
            n += 1
            write(os.path.join(dm, name, rel), data, BASE + 5000 + n * 37)
            man['dm'][name][rel] = {'size': len(data), 'sha': sha(data), 'mtime': BASE + 5000 + n * 37}
    # six 4 MB files copied through a 4 KB buffer (BUFFER 4 in big.prefs): thousands of blocks, so STOP lands inside the
    # run on KS1.3 and on the faster KS3.1 (32 KB buffers finished 24 MB in about 2 s there)
    man['dm']['srcbig'] = {}
    for i in range(1, 7):
        data = random.Random('big%d' % i).randbytes(4 * 1024 * 1024)
        write(os.path.join(dm, 'srcbig', 'g%d.bin' % i), data, BASE + 7000 + i * 41)
        man['dm']['srcbig']['g%d.bin' % i] = {'size': len(data), 'sha': sha(data), 'mtime': BASE + 7000 + i * 41}
    plants = {'old.txt': (b'only on the target: pruned\n', BASE + 9000), 'keep.tmp': (b'excluded: never pruned\n', BASE + 9001)}
    for k, (data, m) in plants.items():
        man['dm']['plants'][k] = {'size': len(data), 'sha': sha(data), 'mtime': m}
    for r in ['r%d' % i for i in range(1, DM_ROUNDS + 1)] + ['rfg']:
        os.makedirs(os.path.join(dm, r, 'alpha'))
        for k, (data, m) in plants.items():
            write(os.path.join(dm, r, 'beta', k), data, m)
    for r in ('ridle', 'rsched', 'rbig', 'rtrim', 'rwb', 'rbad', 'rrl'):
        os.makedirs(os.path.join(dm, r))
    # a log that is already over the 64 KB cap: the daemon must trim it (oldest half dropped)
    lines = ''.join('00:00:00 filler line %05d %s\n' % (i, 'x' * 40) for i in range(1100))
    write(os.path.join(dm, 'trim', 'trim.log'), lines.encode('latin-1'), BASE)
    man['dm']['trimlog'] = {'size': len(lines), 'lines': 1100}
    pf = os.path.join(dm, 'prefs')
    os.makedirs(pf)
    D = 'Work:os/dm'

    def prefs(name, body):
        with open(os.path.join(pf, name), 'w', newline='\n') as f:
            f.write(body)

    for r in ['r%d' % i for i in range(1, DM_ROUNDS + 1)] + ['rfg']:
        prefs('a-%s.prefs' % r if r != 'rfg' else 'fg.prefs',
              '; the lifecycle prefs: two jobs, no schedule (jobs run on NOW)\n'
              'JOB "Alpha" SOURCE "%s/src" TARGET "%s/%s/alpha"\nEXCLUDE #?.tmp\nEXCLUDE skipdir\n'
              'JOB "Beta" SOURCE "%s/src2" TARGET "%s/%s/beta" PRUNE MAXPRUNE 50\nEXCLUDE #?.tmp\n'
              'LOG "Work:os/out/dm-%s.log"\nBUFFER 32\nTOLERANCE 2\n' % (D, D, r, D, D, r, r))
    prefs('bad.prefs', '; line 1: a file with five mistakes and one good job\nFROBNICATE 7\n'
          'JOB "Good" SOURCE "%s/src2" TARGET "%s/rbad/good" EVERY soon\nJOB "NoTarget" SOURCE "%s/src"\n'
          'BUFFER 99\nLOG "Work:os/out/dm-bad.log"\nEXCLUDE #?.tmp\n' % (D, D, D))
    prefs('none.prefs', '; nothing to do here\nBUFFER 32\n')
    prefs('idle.prefs', 'JOB "Idle" SOURCE "%s/src2" TARGET "%s/ridle/i"\nLOG "Work:os/out/dm-idle.log"\n' % (D, D))
    prefs('sched.prefs', 'JOB "Tick" SOURCE "%s/src2" TARGET "%s/rsched/t" EVERY 1\nEXCLUDE #?.tmp\nLOG "Work:os/out/dm-sched.log"\n' % (D, D))
    prefs('big.prefs', 'JOB "Big" SOURCE "%s/srcbig" TARGET "%s/rbig/big"\nBUFFER 4\nLOG "Work:os/out/dm-big.log"\n' % (D, D))
    prefs('trim.prefs', 'JOB "Trim" SOURCE "%s/src2" TARGET "%s/rtrim/t"\nLOG "%s/trim/trim.log"\n' % (D, D, D))
    prefs('wb.prefs', 'JOB "WB" SOURCE "%s/src2" TARGET "%s/rwb/w"\nLOG "Work:os/out/dm-wb.log"\n' % (D, D))
    os.makedirs(os.path.join(dm, 'wb'))


SN_SRC = {'a.txt': ('text', 'alpha line\n', 700), 'sub/b.txt': ('text', 'beta line\n', 1500), 'c.bin': ('bin', 'sn-c', 4000)}


def sn_fixture(root, man):
    """SHARE/os/sn: the snapshot suite (tools/checksnap.py says what is expected). `src` is never written by anything
    (checked byte for byte at the end); srcmodA and srcmodB are changed by the boot disk between runs."""
    sn = os.path.join(root, 'sn')
    man['sn'] = {'src': {}, 'plants': {}}
    n = 0
    for name in ('src', 'srcmodA', 'srcmodB'):
        for rel, (kind, a, size) in SN_SRC.items():
            data = text(a, size) if kind == 'text' else det(size, a)
            n += 1
            write(os.path.join(sn, name, rel), data, BASE + 11000 + n * 29)
            if name == 'src':
                man['sn']['src'][rel] = {'size': len(data), 'sha': sha(data), 'mtime': BASE + 11000 + n * 29}
    os.makedirs(os.path.join(sn, 'bin'))
    os.makedirs(os.path.join(sn, 'arch'))
    for k in ('failplant.lha', 'stopplant.lha'):                  # an earlier good archive that a failed or abandoned snapshot must not damage
        data = ('OLD ARCHIVE %s\n' % k).encode('latin-1')
        write(os.path.join(sn, 'arch', k), data, BASE + 12000)
        man['sn']['plants'][k] = {'size': len(data), 'sha': sha(data), 'mtime': BASE + 12000}
    for d in ('c1', 'c3', 'ramlog'):
        os.makedirs(os.path.join(sn, d))
    for d in ('tfixed', 'tdated', 'tnolha', 'tfail', 'tstop', 'tdflt', 'tfg', 'tdry', 'tin', 'tin2', 'wbA', 'wbB'):
        os.makedirs(os.path.join(sn, d))
    for r in (1, 2, 3):
        os.makedirs(os.path.join(sn, 'tm', 'r%d' % r))
    pf = os.path.join(sn, 'prefs')
    os.makedirs(pf)
    S = 'Work:os/sn'

    def prefs(name, body):
        with open(os.path.join(pf, name), 'w', newline='\n') as f:
            f.write(body)

    def one(name, job, src, tgt, snap, lha, log, extra=''):
        prefs(name + '.prefs', 'JOB "%s" SOURCE "%s/%s" TARGET "%s/%s"\n%sSNAPSHOT "%s"%s\nLOG "Work:os/out/sn-%s.log"\n%s' % (
            job, S, src, S, tgt, '', snap, extra, log, ('LHA "%s"\n' % lha) if lha else ''))

    one('fixed', 'Fixed', 'srcmodA', 'tfixed', S + '/arch/fixed.lha', S + '/bin/fakelha', 'fixed')
    one('dated', 'Dated', 'srcmodB', 'tdated', S + '/arch/dated.lha', S + '/bin/fakelha', 'dated', ' DATED')
    one('nolha', 'NoLha', 'src', 'tnolha', S + '/arch/nolha.lha', S + '/bin/nolha', 'nolha')
    one('fail', 'Fail', 'src', 'tfail', S + '/arch/failplant.lha', S + '/bin/fakelhafail', 'fail')
    one('stop', 'Stop', 'src', 'tstop', S + '/arch/stopplant.lha', S + '/bin/fakelhaslow', 'stop')
    one('dflt', 'Dflt', 'src', 'tdflt', S + '/arch/default.lha', None, 'dflt')
    one('fg', 'Fg', 'src', 'tfg', S + '/arch/fg.lha', S + '/bin/fakelha', 'fg')
    one('dry', 'Dry', 'src', 'tdry', S + '/arch/dry.lha', S + '/bin/fakelha', 'dry')
    # the textual check catches the plain case when the prefs are read; the "//" (parent) spelling gets past the text and is
    # caught at run time by comparing the locks
    one('in', 'In', 'src', 'tin', S + '/tin/x.lha', S + '/bin/fakelha', 'in')
    one('in2', 'In2', 'src', 'tin2', S + '/arch//tin2/x.lha', S + '/bin/fakelha', 'in2')
    for r in (1, 2, 3):
        one('m-r%d' % r, 'M%d' % r, 'src', 'tm/r%d' % r, S + '/arch/m-r%d.lha' % r, S + '/bin/fakelha', 'm-r%d' % r)
    prefs('wbb.prefs', '; Workbench start with no job in the file\nLOG "Work:os/out/sn-wbb.log"\nFROBNICATE 1\nBUFFER 32\n')


def main():
    argv = sys.argv[1:]
    icon_file = argv[argv.index('--icon') + 1] if '--icon' in argv else None
    args = [a for a in argv if not a.startswith('--') and a != icon_file]
    share = args[0]
    icon = open(icon_file, 'rb').read() if icon_file and os.path.exists(icon_file) else det(234, 'icon')
    root = os.path.join(share, 'os')
    shutil.rmtree(root, ignore_errors=True)
    src = os.path.join(root, 'src')
    os.makedirs(os.path.join(root, 'out'))

    files = source_files(icon)
    man = {'base': BASE, 'files': {}, 'dirs': {}, 'long': LONG, 'reserved': RESERVED, 'tests': {},
           'comments': {'readme.txt': 'Read me first', 'sub': 'A drawer comment', 'sub/a.txt': 'Keep the note'},
           'prot': {'locked.txt': '----rw--'}}
    mt = {}
    for i, (rel, data) in enumerate(files.items()):
        mt[rel] = BASE + i * 37
        write(os.path.join(src, rel), data, mt[rel])
        man['files'][rel] = {'size': len(data), 'sha': sha(data), 'mtime': mt[rel]}
    dirs = sorted({os.path.dirname(r) for r in files} - {''}, key=lambda d: -d.count('/'))
    for j, d in enumerate(dirs):            # drawer dates last: writing into a drawer changes its date
        t = BASE + 200000 + j * 11
        os.utime(os.path.join(src, d), (t, t))
        man['dirs'][d] = t
    os.utime(src, (BASE + 300000, BASE + 300000))
    man['dirs'][''] = BASE + 300000

    n26, n27, n30 = (long_names()[k] for k in (26, 27, 30))
    plants = {t: {} for t in TESTS}

    def plant(t, rel, data, delta, why):
        """a file on the target of test t; data None = the source's bytes; delta = mtime - source mtime"""
        d = files[rel] if data is None else data
        m = (mt.get(rel, BASE)) + delta
        plants[t][rel] = {'size': len(d), 'sha': sha(d), 'mtime': m, 'why': why}
        for rd in ROUNDS:
            write(os.path.join(root, 'r%d' % rd, t, rel), d, m)

    for rd in ROUNDS:
        for t in TESTS:
            os.makedirs(os.path.join(root, 'r%d' % rd, t))
    # M2 plants: files that exist on the target only ("extras"), and a stale/old state to replace
    EX5 = [('extra1.txt', b'only on the target 1\n'), ('x/extra2.txt', b'only on the target 2\n'),
           ('sub/extra3.txt', b'only on the target 3\n'), ('extra4.bin', b'only on the target 4\n'),
           ('d8/a/extra5.txt', b'only on the target 5\n')]
    for rel, data in EX5:
        for t in ('t11', 't12b', 't12c', 't13b'):
            plant(t, rel, data, 5, 'extra file on the target (not on the source)')
    plant('t12a', 'extra.txt', b'only on the target\n', 5, 'extra file')
    plant('t12a', 'gone/f.txt', b'in a drawer only on the target\n', 5, 'extra file in an extra drawer')
    plant('t12a', 'old.txt.bak', b'a backup of a file that is gone\n', 5, 'a .bak is never pruned')
    plant('t12d', 'extra.txt', b'only on the target\n', 5, 'extra file')
    plant('t12e', 'extra.txt', b'only on the target\n', 5, 'extra file')
    plant('t12e', 'gone/f.txt', b'in a drawer only on the target\n', 5, 'extra file in an extra drawer')
    for t in ('t13a',):
        plant(t, 'extra.txt', b'only on the target\n', 5, 'extra file')
        plant(t, 'gone/f.txt', b'in a drawer only on the target\n', 5, 'extra file in an extra drawer')
        plant(t, 'old.txt.bak', b'a backup of a file that is gone\n', 5, 'a .bak is never pruned')
        plant(t, 'readme.txt', None, 0, 'equal date, same size')
        plant(t, 'sub/a.txt', text('OLD a.txt\n', 500), -10, 'source newer by 10 s')
        plant(t, 'sub/deeper/c.bin', det(len(files['sub/deeper/c.bin']), 'c'), 10, 'target newer by 10 s: conflict')
    plant('t13b', 'readme.txt', None, 0, 'equal date, same size')
    # T03: source newer / equal / older, tolerance edges, size differs, backups
    plant('t03', 'readme.txt', None, 0, 'equal date, same size')
    plant('t03', 'sub/a.txt', text('OLD a.txt\n', 500), -10, 'source newer by 10 s')
    plant('t03', 'sub/a.txt.bak', text('stale bak\n', 77), -999, 'stale backup, must be replaced')
    plant('t03', 'sub/deeper/b.txt', text('size differs\n', 333), 0, 'same date, size differs')
    plant('t03', 'sub/deeper/c.bin', det(len(files['sub/deeper/c.bin']), 'c'), 10, 'target newer by 10 s: conflict')
    plant('t03', 'tool', det(len(files['tool']), 'tool2'), -2, 'older by 2 s: inside the tolerance')
    plant('t03', 'tool.info', det(len(icon), 'icon2'), -3, 'older by 3 s: replace')
    plant('t03', 'empty.dat', b'', -3, 'older by 3 s, zero bytes')
    plant('t03', 'big.bin', det(len(files['big.bin']), 'big2'), 2, 'newer by 2 s: inside the tolerance')
    plant('t03', 'locked.txt', text('older locked\n', 400), -10, 'delete-protected (set on the Amiga), older')
    plant('t03', 'names/' + n26, text('old\n', 176), -10, '26 characters: name.bak fits')
    plant('t03', 'names/' + n27, text('old\n', 177), -10, '27 characters: no .bak')
    plant('t03', 'names/' + n30, text('old\n', 180), -10, '30 characters: no .bak')
    plant('t03', 'extra.txt', b'only on the target\n', BASE + 5 - BASE, 'not on the source: never deleted')
    # T05: an icon missing next to a current file
    plant('t05', 'tool', None, 0, 'file is current, its icon is missing')
    for rd in ROUNDS:
        os.makedirs(os.path.join(root, 'r%d' % rd, 't05', 'sub'))
    # T10: leftovers of a crash
    junk = text('half written\n', 100)
    plant('t10', '~osync.tmp', junk, 0, 'leftover temp: deleted')
    plant('t10', 'sub/~osync.old', text('OLD a.txt before the crash\n', 500), mt['sub/a.txt'] - 100 - BASE,
          'old a.txt, final missing: restored, then replaced')
    plant('t10', 'sub/deeper/~osync.tmp', junk, 0, 'leftover temp: deleted')
    plant('t10', 'd8/a/f.txt', None, 0, 'final present and current')
    plant('t10', 'd8/a/~osync.old', text('stale old\n', 60), 0, 'old copy whose final exists: deleted')

    def acts(default, over):
        a = {rel: default for rel in files if rel not in RESERVED}
        for rel in LONG:
            a[rel] = 'badname'
        a.update(over)
        return a

    T = man['tests']
    T['t01'] = {'src': '', 'actions': acts('copy', {})}
    T['t03'] = {'src': '', 'actions': acts('copy', {
        'readme.txt': 'skip', 'sub/a.txt': 'replace', 'sub/deeper/b.txt': 'replace',
        'sub/deeper/c.bin': 'conflict', 'tool': 'skip', 'tool.info': 'replace', 'empty.dat': 'replace',
        'big.bin': 'skip', 'locked.txt': 'replace', 'names/' + n26: 'replace',
        'names/' + n27: 'replace', 'names/' + n30: 'replace'}),
        'backup': {'sub/a.txt': 'sub/a.txt.bak', 'sub/deeper/b.txt': 'sub/deeper/b.txt.bak',
                   'tool.info': 'tool.info.bak', 'empty.dat': 'empty.dat.bak',
                   'locked.txt': 'locked.txt.bak', 'names/' + n26: 'names/' + n26 + '.bak'}}
    T['t05'] = {'src': '', 'actions': acts('copy', {'tool': 'skip'})}
    T['t06'] = {'src': 'names', 'actions': {r: a for r, a in acts('copy', {}).items() if r.startswith('names/')}}
    T['t10'] = {'src': '', 'actions': acts('copy', {'sub/a.txt': 'replace', 'd8/a/f.txt': 'skip'}),
                'backup': {'sub/a.txt': 'sub/a.txt.bak'},
                'gone': ['~osync.tmp', 'sub/~osync.old', 'sub/deeper/~osync.tmp', 'd8/a/~osync.old']}
    allcopy = acts('copy', {})
    copyall = lambda over: acts('copy', over)
    T['t11'] = {'src': '', 'actions': allcopy, 'result': 5, 'noprune': True}
    T['t12a'] = {'src': '', 'actions': allcopy, 'result': 5, 'prune': ['extra.txt', 'gone/f.txt', 'gone'],
                 'prune_line': [2, 30, 10, 'removed 2 files, 1 drawers'], 'gone': ['extra.txt', 'gone/f.txt', 'gone']}
    T['t12b'] = {'src': '', 'actions': allcopy, 'result': 5, 'prune': [],
                 'prune_line': [5, 33, 10, 'SKIPPED']}
    T['t12c'] = {'src': '', 'actions': allcopy, 'result': 5, 'args': 'MAXPRUNE 20',
                 'prune': [r for r, _ in EX5] + ['x'], 'prune_line': [5, 33, 20, 'removed 5 files, 1 drawers'],
                 'gone': [r for r, _ in EX5] + ['x']}
    T['t12d'] = {'src': '', 'actions': allcopy, 'result': 5, 'prune': [], 'prune_line': [1, 29, 0, 'SKIPPED']}
    T['t12e'] = {'src': '', 'actions': allcopy, 'abort': True}
    t13over = {'readme.txt': 'skip', 'sub/a.txt': 'replace', 'sub/deeper/c.bin': 'conflict'}
    T['t13a'] = {'src': '', 'actions': copyall(t13over), 'result': 5, 'prune': ['extra.txt', 'gone/f.txt', 'gone'],
                 'prune_line': [2, 30, 10, 'removed 2 files, 1 drawers'], 'gone': ['extra.txt', 'gone/f.txt', 'gone'],
                 'backup': {'sub/a.txt': 'sub/a.txt.bak'}}
    T['t13b'] = {'src': '', 'actions': copyall({'readme.txt': 'skip'}), 'result': 5, 'prune': [],
                 'prune_line': [5, 33, 10, 'SKIPPED']}
    for t in ('t09a', 't09b', 't14', 't19a'):
        T[t] = {'src': '', 'actions': {}}
    for t in TESTS:
        T[t]['plant'] = plants[t]

    if '--perf' in argv:
        ps = os.path.join(root, 'perf', 'src')
        write(os.path.join(ps, 'one.bin'), det(1024 * 1024, 'perf'), BASE)
        for d in range(4):
            for i in range(25):
                n = 800 + (i * 137) % 3000
                write(os.path.join(ps, 'd%d' % d, 'f%02d.dat' % i), det(n, 'p%d%d' % (d, i)), BASE + d * 100 + i)
        for k in 'abcd':
            os.makedirs(os.path.join(root, 'perf', k))
    # M2: five 120 KB files (T08 disk full, T09 abort), a 400 KB filler for the floppy, and the content
    # of the read-only volume ROV: (T07; the emulator mounts os/ro read-only)
    s8 = os.path.join(root, 'src8')
    man['src8'] = {}
    for i in range(1, 6):
        d = det(122880, 'f8%d' % i)
        write(os.path.join(s8, 'f%d.bin' % i), d, BASE + i * 41)
        man['src8']['f%d.bin' % i] = {'size': len(d), 'sha': sha(d), 'mtime': BASE + i * 41}
    os.utime(s8, (BASE + 400000, BASE + 400000))
    man['src8_dir'] = BASE + 400000
    write(os.path.join(root, 'filler.bin'), det(400000, 'filler'), BASE)
    man['ro'] = {}
    for rel, data, dt in (('t07a/readme.txt', text('OLD readme on the read-only volume\n', 2000), -10),
                          ('t07a/keep.txt', b'keep me\n', 0)):
        write(os.path.join(root, 'ro', rel), data, BASE + dt)
        man['ro'][rel] = {'size': len(data), 'sha': sha(data), 'mtime': BASE + dt}
    if '--t19' in argv:
        t = os.path.join(root, 't19')
        os.makedirs(os.path.join(t, 'src0'))                      # an empty source drawer
        write(os.path.join(t, 'src1', 'a.txt'), text('one file\n', 1000), BASE)
        for rd in (1, 2):
            r = os.path.join(t, 'r%d' % rd)
            for d in ('e', 'o'):
                os.makedirs(os.path.join(r, d))
            write(os.path.join(r, 'p', 'a.txt'), text('older\n', 1000), BASE - 10)
            write(os.path.join(r, 'q', 'a.txt'), text('older\n', 1000), BASE - 10)
            write(os.path.join(r, 'q', 'a.txt.bak'), text('bak\n', 50), BASE - 99)
            write(os.path.join(r, 'x1'), b'rename me\n', BASE)
            write(os.path.join(r, 'x3'), b'note me\n', BASE)
    global DM_ROUNDS
    if '--rounds' in argv:
        DM_ROUNDS = int(argv[argv.index('--rounds') + 1])
    if '--daemon' in argv:
        dm_fixture(root, man)
    if '--snap' in argv:
        sn_fixture(root, man)
    json.dump(man, open(os.path.join(root, 'manifest.json'), 'w'), indent=1, sort_keys=True)
    print('fixture: %d source files in %s' % (len(files), src))


if __name__ == '__main__':
    main()
