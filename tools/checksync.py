#!/usr/bin/env python3
"""Check the results of testsync.sh on the PC (SPEC section 11).

    checksync.py SHARE --kick ks13|ks31 --tests t01,t02,... --rounds 1,2 [--results DIR]

SHARE is the emulator's Work: folder. Reads
    SHARE/os/manifest.json     the fixture (mkfixture.py): source files, planted target states, the
                               action the engine must take for every file of every test
    SHARE/os/out/*.txt         what the boot disk wrote: "oasissync RUN" output, Oasis "CMD TREE"
                               dumps (path|size|protection|days/min/ticks|comment) and "CMD MEM"
    SHARE/os/src, r1/, r2/     the trees themselves (file bytes and dates, seen from the PC)
Checks per test and round: the events and counts the engine printed, every target file (bytes and
date on the PC; size, protection, exact AmigaDOS date and filenote from the Amiga-side dump), no
stray files, backups, leftovers gone, T04 (the SOURCE tree is unchanged after every test, on the
Amiga side and, at the end, byte- and date-identical to the fixture on the PC), and the second-round
AvailMem check. Exit status 1 if anything failed.
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import sys

fails = 0


def check(ok, what, detail=''):
    global fails
    print(('PASS ' if ok else 'FAIL ') + what + ((' -- ' + detail) if detail and not ok else ''))
    if not ok:
        fails += 1
    return ok


def info(msg):
    print('INFO ' + msg)


def read(path):
    return open(path, encoding='latin-1').read() if os.path.exists(path) else None


def tree(txt):
    """TREE dump -> {rel.lower(): (size, prot, date, comment)}"""
    out = {}
    for line in (txt or '').splitlines():
        p = line.split('|')
        if len(p) == 5:
            out[p[0].lower()] = tuple(p[1:])
    return out


def sha_file(p):
    return hashlib.sha256(open(p, 'rb').read()).hexdigest()


def host_files(root):
    """every file and drawer below root as a lowercase relative path (UAE bookkeeping files left out)"""
    files, dirs = set(), set()
    for dp, dn, fn in os.walk(root):
        for n in fn:
            if not n.startswith('_UAEFSDB'):
                files.add(os.path.relpath(os.path.join(dp, n), root).replace(os.sep, '/').lower())
        for n in dn:
            dirs.add(os.path.relpath(os.path.join(dp, n), root).replace(os.sep, '/').lower())
    return files, dirs


EVENT = re.compile(r'^(COPY|REPLACE|CONFLICT|BADNAME|RESTORE|CLEAN|ERROR)\s+(.*)$')
SUMMARY = re.compile(r'^Seen (\d+) copied (\d+) replaced (\d+) skipped (\d+) conflicts (\d+) badnames (\d+) '
                     r'errors (\d+) drawers (\d+) bytes (\d+)')


def parse_run(txt):
    ev, other, summ = {}, [], None
    for line in (txt or '').splitlines():
        m = SUMMARY.match(line)
        if m:
            summ = dict(zip(('seen', 'copied', 'replaced', 'skipped', 'conflicts', 'badnames', 'errors',
                             'drawers', 'bytes'), map(int, m.groups())))
            continue
        m = EVENT.match(line)
        if m:
            kind, rest = m.groups()
            if kind in ('COPY', 'REPLACE', 'CONFLICT', 'BADNAME'):
                ev[rest.split(' (')[0].strip().lower()] = kind
            else:
                other.append((kind, rest))
    return ev, other, summ


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('share')
    ap.add_argument('--kick', default='ks13')
    ap.add_argument('--tests', default='t01')
    ap.add_argument('--rounds', default='1')
    ap.add_argument('--results')
    a = ap.parse_args()
    root = os.path.join(a.share, 'os')
    out = os.path.join(root, 'out')
    man = json.load(open(os.path.join(root, 'manifest.json')))
    tests = a.tests.split(',')
    rounds = [int(x) for x in a.rounds.split(',')]
    src0txt = read(os.path.join(out, 'src0.txt'))
    src0 = tree(src0txt)
    print('== OasisSync checks, %s, tests %s, rounds %s' % (a.kick, a.tests, a.rounds))
    check(read(os.path.join(out, 'start.txt')) is not None, 'boot disk started')
    # names over 30 characters are shown truncated by the host file system and cannot be opened
    visible = [r for r in man['files'] if r not in man['long']]
    check(all(r.lower() in src0 for r in visible), 'source baseline dump lists the fixture',
          'missing: %s' % [r for r in visible if r.lower() not in src0][:4])
    check(read(os.path.join(out, 'done.txt')) is not None, 'test script ran to the end')

    for rd in rounds:
        for t in tests:
            tname = 't01' if t == 't02' else t
            spec = man['tests'][tname]
            rr = os.path.join(root, 'r%d' % rd, tname)
            tag = 'r%d %s' % (rd, t.upper())
            ev, other, summ = parse_run(read(os.path.join(out, 'r%d-%s.txt' % (rd, t))))
            tdump = tree(read(os.path.join(out, 'r%d-%s-tree.txt' % (rd, t))))
            pre = (spec['src'] + '/') if spec['src'] else ''
            actions = {r[len(pre):]: act for r, act in spec['actions'].items() if r.startswith(pre)}
            plant = {r: v for r, v in spec['plant'].items()}

            if t == 't02':
                exp = {k: 'skip' for k, v in actions.items() if v != 'badname'}
                exp.update({k: 'badname' for k, v in actions.items() if v == 'badname'})
                actions = exp
                plant = {}
            cnt = {k: sum(1 for v in actions.values() if v == k)
                   for k in ('copy', 'replace', 'skip', 'conflict', 'badname')}
            # --- what the engine said
            if not check(summ is not None, tag + ' run output has a summary line'):
                summ = {k: -1 for k in ('seen', 'copied', 'replaced', 'skipped', 'conflicts', 'badnames',
                                        'errors', 'drawers', 'bytes')}
            want = {'seen': len(actions), 'copied': cnt['copy'], 'replaced': cnt['replace'],
                    'skipped': cnt['skip'], 'conflicts': cnt['conflict'], 'badnames': cnt['badname'],
                    'errors': 0}
            got = {k: summ[k] for k in want}
            check(got == want, tag + ' counts', 'got %s want %s' % (got, want))
            kind = {'copy': 'COPY', 'replace': 'REPLACE', 'conflict': 'CONFLICT', 'badname': 'BADNAME'}
            def shown(r, v):    # a name over 30 characters is reported as the handler shows it: cut at 30
                d, _, n = r.rpartition('/')
                return ((d + '/') if d else '') + n
            wev = {shown(r, v).lower(): kind[v] for r, v in actions.items() if v in kind}
            check(ev == wev, tag + ' events',
                  'missing %s; unexpected %s' % (sorted(set(wev.items()) - set(ev.items()))[:4],
                                                  sorted(set(ev.items()) - set(wev.items()))[:4]))
            check(not [o for o in other if o[0] == 'ERROR'], tag + ' no ERROR lines',
                  str([o for o in other if o[0] == 'ERROR'][:3]))
            # --- every target file, on the PC and in the Amiga dump
            bad = []
            for rel, act in sorted(actions.items()):
                p = os.path.join(rr, rel)
                srel = pre + rel
                if act in ('copy', 'replace'):
                    sf = man['files'][srel]
                    if not os.path.isfile(p):
                        bad.append('missing ' + rel)
                        continue
                    if sha_file(p) != sf['sha']:
                        bad.append('bytes differ ' + rel)
                    if int(os.path.getmtime(p)) != sf['mtime']:
                        bad.append('host date differs %s (%d != %d)' % (rel, int(os.path.getmtime(p)), sf['mtime']))
                    s_ent, t_ent = src0.get(srel.lower()), tdump.get(rel.lower())
                    if s_ent is None or t_ent is None:
                        bad.append('not in dump ' + rel)
                    elif s_ent != t_ent:
                        bad.append('Amiga metadata %s: %s != %s' % (rel, t_ent, s_ent))
                elif act in ('skip', 'conflict'):
                    pl = plant.get(rel)
                    if pl is None and t == 't02':
                        continue
                    if pl is None:
                        bad.append('no plant for ' + rel)
                    elif not os.path.isfile(p) or sha_file(p) != pl['sha'] or int(os.path.getmtime(p)) != pl['mtime']:
                        bad.append('%s was touched (%s)' % (rel, act))
                elif act == 'badname':
                    if os.path.exists(p):
                        bad.append('badname file was copied: ' + rel)
            check(not bad, tag + ' target files (bytes, dates, Amiga size/protection/date/filenote)',
                  '; '.join(bad[:6]))
            # backups
            if t != 't02':
                bad = []
                for rel, bak in spec.get('backup', {}).items():
                    p = os.path.join(rr, bak)
                    pl = plant.get(rel) if rel in plant else None
                    if rel == 'sub/a.txt' and tname == 't10':
                        pl = plant['sub/~osync.old']
                    if not os.path.isfile(p):
                        bad.append('no backup ' + bak)
                    elif pl and (sha_file(p) != pl['sha'] or int(os.path.getmtime(p)) != pl['mtime']):
                        bad.append('backup %s is not the old file' % bak)
                for rel, act in actions.items():
                    if act == 'replace' and rel not in {k[len(pre):] for k in spec.get('backup', {})}:
                        if os.path.exists(os.path.join(rr, rel + '.bak')) and (rel + '.bak') not in plant:
                            bad.append('unexpected backup of ' + rel)
                check(not bad, tag + ' backups (.bak kept when the name fits 30 characters)', '; '.join(bad[:6]))
                gone = [g for g in spec.get('gone', []) if t == tname and os.path.exists(os.path.join(rr, g))]
                check(not gone, tag + ' leftovers cleaned up', ', '.join(gone))
            # nothing else on the target
            files, dirs = host_files(rr)
            expect = {r.lower() for r, v in actions.items() if v != 'badname'}
            expect |= {(k[len(pre):]).lower() for k in spec.get('backup', {}).values() if True}
            expect |= {r.lower() for r in plant if r not in spec.get('gone', [])}
            expect |= {b.lower() for b in spec.get('backup', {}).values()}
            stray = sorted(f for f in files if f not in expect)
            check(not stray, tag + ' no stray files on the target', ', '.join(stray[:6]))
            # drawers
            sdirs = {d.lower() for d in man['dirs'] if d and d.lower().startswith(pre.lower())}
            want_dirs = {d[len(pre):] for d in sdirs if d != pre.rstrip('/').lower() and
                         any(r.lower().startswith(d + '/') and v not in ('badname',) for r, v in
                             {k: v for k, v in spec['actions'].items()}.items())}
            miss = sorted(d for d in want_dirs if d not in dirs)
            check(not miss, tag + ' drawers created', ', '.join(miss))
            # drawer dates (the source drawer date is copied for drawers that were changed)
            if t in ('t01', 't06'):
                bad = []
                for d in sorted(want_dirs):
                    s_ent, t_ent = src0.get(pre.lower() + d), tdump.get(d)
                    if not s_ent or not t_ent:
                        bad.append('%s not in the dumps' % d)
                    elif s_ent[2] != t_ent[2]:
                        bad.append('%s %s != %s' % (d, t_ent[2], s_ent[2]))
                check(not bad, tag + ' drawer dates copied', '; '.join(bad[:4]))
            # T04: the source on the Amiga side after this test
            check(tree(read(os.path.join(out, 'r%d-%s-src.txt' % (rd, t)))) == src0 and src0,
                  tag + ' T04 source dump unchanged')
        # T02: the second run changes nothing on the target
        if 't01' in tests and 't02' in tests:
            t1 = read(os.path.join(out, 'r%d-t01-tree.txt' % rd))
            t2 = read(os.path.join(out, 'r%d-t02-tree.txt' % rd))
            check(bool(t1) and t1 == t2, 'r%d T02 target dump identical after the re-run (no date changed)' % rd)

    # T04 on the PC: the source tree is byte- and date-identical to the fixture
    bad = []
    files, dirs = host_files(os.path.join(root, 'src'))
    for rel, sf in man['files'].items():
        p = os.path.join(root, 'src', rel)
        if not os.path.isfile(p):
            bad.append('missing ' + rel)
        elif sha_file(p) != sf['sha'] or os.path.getsize(p) != sf['size']:
            bad.append('bytes changed ' + rel)
        elif int(os.path.getmtime(p)) != sf['mtime']:
            bad.append('date changed %s (%d != %d)' % (rel, int(os.path.getmtime(p)), sf['mtime']))
    for rel in sorted(files - {r.lower() for r in man['files']}):
        bad.append('new file in the source ' + rel)
    for d, t in man['dirs'].items():
        if d and int(os.path.getmtime(os.path.join(root, 'src', d))) != t:
            bad.append('drawer date changed ' + d)
    check(not bad, 'T04 source tree byte- and date-identical to the fixture (%d files)' % len(man['files']),
          '; '.join(bad[:6]))

    # AvailMem: the second round must end where the first one did
    def mem(n):
        m = read(os.path.join(out, n))
        if not m:
            return None
        w = m.split()
        return {w[i]: int(w[i + 1]) for i in range(0, len(w) - 1, 2)}
    ms = [(r, mem('mem-r%d.txt' % r)) for r in rounds]
    for r, m in ms:
        if m:
            info('AvailMem after round %d: %s' % (r, m))
    if len(ms) >= 2 and all(m for _, m in ms):
        (ra, ma), (rb, mb) = ms[-2], ms[-1]
        check(ma == mb, 'T19 AvailMem unchanged by the last round (round %d vs round %d)' % (ra, rb),
              '%s vs %s' % (ma, mb))
        if len(ms) >= 3:
            d = {k: ms[1][1][k] - ms[0][1][k] for k in ms[0][1]}
            info('AvailMem change from round 1 to round 2 (one-off cost of first use): %s' % d)

    if a.results:
        os.makedirs(a.results, exist_ok=True)
        for n in sorted(os.listdir(out)):
            if n.endswith('.txt'):
                shutil.copy(os.path.join(out, n), os.path.join(a.results, n))
        shutil.copy(os.path.join(root, 'manifest.json'), os.path.join(a.results, 'manifest.json'))
    print('ALL PASSED' if not fails else '%d FAILED' % fails)
    sys.exit(1 if fails else 0)


if __name__ == '__main__':
    main()
