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


# ---- M2: errors, abort, prune, DRY, volumes ---------------------------------------------------

PRUNE_LINE = re.compile(r'^Prune candidates (\d+) of (\d+) files, limit (\d+) percent: (.*)$')


def parse2(txt):
    """everything a run printed, for the M2 checks"""
    r = {'ev': {}, 'wev': {}, 'prune': set(), 'wprune': set(), 'errors': [], 'aborted': False, 'stop': False,
         'skipjob': False, 'pruneskip': False, 'result': None, 'prune_line': None, 'summ': None, 'allocs': None,
         'got': txt is not None}
    for line in (txt or '').splitlines():
        m = SUMMARY.match(line)
        if m:
            r['summ'] = dict(zip(('seen', 'copied', 'replaced', 'skipped', 'conflicts', 'badnames', 'errors',
                                  'drawers', 'bytes'), map(int, m.groups())))
            continue
        m = PRUNE_LINE.match(line)
        if m:
            r['prune_line'] = [int(m.group(1)), int(m.group(2)), int(m.group(3)), m.group(4).split(' (')[0]]
            continue
        m = re.match(r'^Result (\d+)', line)
        if m:
            r['result'] = int(m.group(1))
            continue
        m = re.match(r'^Allocs (\d+)', line)
        if m:
            r['allocs'] = int(m.group(1))
            continue
        m = re.match(r'^ERROR (\d+) (\S+)\s*(.*)$', line)
        if m:
            r['errors'].append((int(m.group(1)), m.group(2), m.group(3)))
            continue
        m = re.match(r'^(WOULD )?(PRUNE) (.*)$', line)
        if m:
            (r['wprune'] if m.group(1) else r['prune']).add(m.group(3).replace(' (drawer)', '').lower())
            continue
        m = re.match(r'^WOULD (COPY|REPLACE) (.*)$', line)
        if m:
            r['wev'][m.group(2).lower()] = m.group(1)
            continue
        m = EVENT.match(line)
        if m and m.group(1) in ('COPY', 'REPLACE', 'CONFLICT', 'BADNAME'):
            r['ev'][m.group(2).split(' (')[0].strip().lower()] = m.group(1)
            continue
        if line.startswith('ABORTED'):
            r['aborted'] = True
        elif line.startswith('STOP'):
            r['stop'] = True
        elif line.startswith('SKIPJOB'):
            r['skipjob'] = True
        elif line.startswith('PRUNESKIP'):
            r['pruneskip'] = True
    return r


def host_tree(root):
    """{relative path (lowercase): (size, sha, mtime)} of every file below root, UAE bookkeeping left out"""
    out = {}
    for dp, dn, fn in os.walk(root):
        for n in fn:
            if n.startswith('_UAEFSDB'):
                continue
            p = os.path.join(dp, n)
            out[os.path.relpath(p, root).replace(os.sep, '/').lower()] = (os.path.getsize(p), sha_file(p),
                                                                           int(os.path.getmtime(p)))
    return out


def src_matches(man, pre, rel, ent):
    """is the host file entry `ent` a complete, correctly dated copy of source file pre+rel?"""
    sf = man['files'].get(pre + rel)
    return sf is not None and ent == (sf['size'], sf['sha'], sf['mtime'])


class Ctx:
    pass


def t_src_unchanged(c, rd, t, what='src'):
    base = {'src': c.src0, 'src8': c.src8_0}[what]
    name = 'r%d-%s-%s.txt' % (rd, t, what)
    check(tree(read(os.path.join(c.out, name))) == base and base, 'r%d %s T04 %s dump unchanged' % (rd, t.upper(), what))


def t_t07(c, rd):
    tag = 'r%d T07' % rd
    for part in 'ab':
        r = parse2(read(os.path.join(c.out, 'r%d-t07-%s.txt' % (rd, part))))
        check(r['got'], '%s %s run output exists' % (tag, part))
        codes = [e[0] for e in r['errors']]
        check(len(codes) == 1 and codes[0] in (214, 223), '%s %s exactly one write-protect error (214 or 223)' % (tag, part),
              'errors %s' % r['errors'])
        check(r['stop'], '%s %s the job stopped at the first refusal (STOP line, no error per file)' % (tag, part))
        check(r['result'] == 10, '%s %s exit code 10' % (tag, part), 'result %s' % r['result'])
        sm = r['summ']
        check(sm is not None and sm['copied'] == 0 and sm['replaced'] == 0, '%s %s nothing was copied' % (tag, part), str(sm))
    # the read-only volume itself is exactly as planted, on the host and as the Amiga sees it
    cur = host_tree(os.path.join(c.root, 'ro'))
    want = {k.lower(): (v['size'], v['sha'], v['mtime']) for k, v in c.man['ro'].items()}
    check(cur == want, tag + ' read-only volume unchanged: no temp file, no partial file, no new drawer',
          'got %s' % sorted(set(cur) ^ set(want)))
    rot = read(os.path.join(c.out, 'r%d-t07-rotree.txt' % rd)) or ''
    check('osync' not in rot.lower() and 't07b' not in rot.lower() and rot.strip() != '', tag + ' Amiga-side dump of ROV: has no ~osync file and no t07b')
    t_src_unchanged(c, rd, 't07')


def t_t08(c, rd):
    tag = 'r%d T08' % rd
    a = parse2(read(os.path.join(c.out, 'r%d-t08-a.txt' % rd)))
    b = parse2(read(os.path.join(c.out, 'r%d-t08-b.txt' % rd)))
    ta = tree(read(os.path.join(c.out, 'r%d-t08-a-tree.txt' % rd)))
    tb = tree(read(os.path.join(c.out, 'r%d-t08-b-tree.txt' % rd)))
    tc = tree(read(os.path.join(c.out, 'r%d-t08-clean-tree.txt' % rd)))
    codes = [e[0] for e in a['errors']]
    check(codes == [221], tag + ' disk full: exactly one ERROR 221', 'errors %s' % a['errors'])
    check(a['stop'], tag + ' the job stopped (STOP line)')
    check(a['result'] == 10, tag + ' exit code 10', 'result %s' % a['result'])
    done = a['summ']['copied'] if a['summ'] else -1
    check(1 <= done <= 4, tag + ' some files fit before the disk was full (copied %d)' % done)
    files_a = {k: v for k, v in ta.items() if k.startswith('os8/')}
    check(not [k for k in ta if 'osync' in k], tag + ' no ~osync.tmp left on the full disk', str(sorted(ta)))
    check(len(files_a) == done and all(v[0] == '122880' for v in files_a.values()),
          tag + ' the disk holds exactly the %d complete files (no partial file)' % done, str(files_a))
    check(b['result'] == 0 and not b['errors'], tag + ' retry after making room: exit 0, no error', 'result %s %s' % (b['result'], b['errors']))
    bs = b['summ'] or {}
    check(bs.get('copied') == 5 - done and bs.get('skipped') == done, tag + ' retry copies the rest and skips what is there',
          str(bs))
    files_b = {k: v for k, v in tb.items() if k.startswith('os8/')}
    exp = {'os8/' + k.lower() for k in c.man['src8']}
    check(set(files_b) == exp and all(v[0] == '122880' for v in files_b.values()) and not [k for k in tb if 'osync' in k],
          tag + ' after the retry all five files are on the floppy, complete', str(sorted(set(files_b) ^ exp)))
    check(not tc, tag + ' floppy cleaned for the next round', str(tc))
    t_src_unchanged(c, rd, 't08', 'src8')
    check(tree(read(os.path.join(c.out, 'r%d-t08-src.txt' % rd))) == c.src0, tag + ' T04 src dump unchanged')


def t_t09(c, rd):
    tag = 'r%d T09' % rd
    ra = os.path.join(c.root, 'r%d' % rd, 't09a')
    rb = os.path.join(c.root, 'r%d' % rd, 't09b')
    a = parse2(read(os.path.join(c.out, 'r%d-t09-a.txt' % rd)))
    b = parse2(read(os.path.join(c.out, 'r%d-t09-b.txt' % rd)))
    cc = parse2(read(os.path.join(c.out, 'r%d-t09-c.txt' % rd)))
    for nm, r, root, pre, total in (('a', a, ra, '', None), ('b', b, rb, None, 5)):
        # b is retried later (run c), so what the aborted run left is only visible in its Amiga-side dump
        ht = host_tree(root) if nm == 'a' else {k: v for k, v in tree(read(os.path.join(c.out, 'r%d-t09-b-tree.txt' % rd))).items()}
        check(r['aborted'] and r['result'] == 10, '%s %s the break stopped the run (ABORTED, exit 10)' % (tag, nm),
              'aborted %s result %s' % (r['aborted'], r['result']))
        check(not [k for k in ht if 'osync' in k], '%s %s no ~osync.tmp left behind' % (tag, nm), str(sorted(ht)))
        if nm == 'a':
            bad = [k for k, v in ht.items() if not src_matches(c.man, '', k, v)]
            lowfiles = {k.lower(): k for k in c.man['files']}
            bad = [k for k, v in ht.items() if k not in lowfiles or not src_matches(c.man, '', lowfiles[k], v)]
            check(not bad, '%s a every file that is there is complete and correctly dated' % tag, str(bad[:4]))
            check(len(ht) < 28, '%s a the run really stopped early (%d of 28 files)' % (tag, len(ht)))
        else:
            ok = [k for k, v in ht.items() if v[0] == '122880' and k in c.man['src8']]
            check(len(ht) == 1 and len(ok) == 1, '%s b exactly one complete file, the second was cut off and removed' % tag, str(ht))
    check(cc['result'] == 0 and not cc['errors'], tag + ' c retry after the abort: exit 0, no error', 'result %s' % cc['result'])
    cs = cc['summ'] or {}
    check(cs.get('copied') == 4 and cs.get('skipped') == 1, tag + ' c retry copies the 4 missing files, skips the 1 there', str(cs))
    ht = host_tree(rb)
    okc = {k: v for k, v in ht.items() if k in c.man['src8'] and v == (c.man['src8'][k]['size'], c.man['src8'][k]['sha'], c.man['src8'][k]['mtime'])}
    check(len(okc) == 5 and len(ht) == 5, tag + ' c all five files complete, bytes and dates equal the source', str(sorted(ht)))
    t_src_unchanged(c, rd, 't09')
    t_src_unchanged(c, rd, 't09', 'src8')


def t_t14(c, rd):
    tag = 'r%d T14' % rd
    for part, what in (('a', 'source Ghost:'), ('b', 'target Ghost:'), ('c', 'source DF2: (no disk)'), ('d', 'target DF2: (no disk)')):
        r = parse2(read(os.path.join(c.out, 'r%d-t14-%s.txt' % (rd, part))))
        codes = [e[0] for e in r['errors']]
        check(r['got'] and len(codes) == 1 and codes[0] in (218, 226), '%s %s one ERROR 218/226, no requester hung the run' % (tag, what),
              'errors %s' % r['errors'])
        check(r['skipjob'] and r['result'] == 10 and r['summ'] is None, '%s %s job skipped (SKIPJOB), exit 10, nothing walked' % (tag, what),
              'skipjob %s result %s' % (r['skipjob'], r['result']))
    check(not host_tree(os.path.join(c.root, 'r%d' % rd, 't14')) and not tree(read(os.path.join(c.out, 'r%d-t14-tree.txt' % rd))),
          tag + ' nothing was written to the real target drawer')
    t_src_unchanged(c, rd, 't14')


def t_t19a(c, rd):
    tag = 'r%d T19a' % rd
    r = parse2(read(os.path.join(c.out, 'r%d-t19a.txt' % rd)))
    sm = r['summ'] or {}
    check(sm.get('copied') == 28 and r['result'] == 5, tag + ' the counted build copied the 28 files (exit 5: two names too long)', str(sm))
    check(r['allocs'] == 1, tag + ' AllocMem calls in the whole run: exactly 1 (the work area), not one per file', 'allocs %s' % r['allocs'])
    t_src_unchanged(c, rd, 't19a')


def t_t12e(c, rd):
    tag = 'r%d T12e' % rd
    r = parse2(read(os.path.join(c.out, 'r%d-t12e.txt' % rd)))
    root = os.path.join(c.root, 'r%d' % rd, 't12e')
    ht = host_tree(root)
    check(r['aborted'] and r['result'] == 10, tag + ' aborted copy phase: exit 10', 'aborted %s result %s' % (r['aborted'], r['result']))
    check(r['pruneskip'] and not r['prune'] and not r['wprune'] and r['prune_line'] is None,
          tag + ' PRUNE did nothing after the copy phase failed (PRUNESKIP)', str(r['prune_line']))
    pl = c.man['tests']['t12e']['plant']
    check(all(k.lower() in ht and ht[k.lower()][1] == v['sha'] for k, v in pl.items()), tag + ' the extra files survive')
    lowfiles = {k.lower(): k for k in c.man['files']}
    bad = [k for k, v in ht.items() if k not in pl and k.lower() not in lowfiles or
           (k in lowfiles and not src_matches(c.man, '', lowfiles[k], v))]
    check(not bad and not [k for k in ht if 'osync' in k], tag + ' whatever was copied is complete, no temp left', str(bad[:4]))
    t_src_unchanged(c, rd, 't12e')


def t_dry(c, rd, t):
    tag = 'r%d %s' % (rd, t.upper())
    before = read(os.path.join(c.out, 'r%d-%s-before.txt' % (rd, t)))
    after = read(os.path.join(c.out, 'r%d-%s-drytree.txt' % (rd, t)))
    check(bool(before) and before == after, tag + ' DRY changed nothing (Amiga-side tree dump identical before and after: size, protection, exact date, note)')
    dry = parse2(read(os.path.join(c.out, 'r%d-%s-dry.txt' % (rd, t))))
    real = parse2(read(os.path.join(c.out, 'r%d-%s.txt' % (rd, t))))
    dev = {k: v for k, v in dry['wev'].items()}
    rev = {k: v for k, v in real['ev'].items() if v in ('COPY', 'REPLACE')}
    check(dev == rev, tag + ' DRY lists exactly the files the real run copied and replaced', 'dry-only %s; real-only %s' % (sorted(set(dev.items()) - set(rev.items()))[:3], sorted(set(rev.items()) - set(dev.items()))[:3]))
    other = lambda r: {k: v for k, v in r['ev'].items() if v in ('CONFLICT', 'BADNAME')}
    check(other(dry) == other(real), tag + ' DRY reports the same conflicts and bad names')
    check(dry['wprune'] == real['prune'], tag + ' DRY lists exactly the entries the real run pruned', 'dry %s real %s' % (sorted(dry['wprune']), sorted(real['prune'])))
    dl, rl = dry['prune_line'], real['prune_line']
    check(dl is not None and rl is not None and dl[:3] == rl[:3] and (dl[3].replace('would remove', 'removed') == rl[3]),
          tag + ' DRY prune line (candidates, files, limit, verdict) equals the real one', '%s vs %s' % (dl, rl))
    keys = ('seen', 'copied', 'replaced', 'skipped', 'conflicts', 'badnames', 'errors', 'bytes')
    ds, rs = dry['summ'] or {}, real['summ'] or {}
    check(ds and all(ds.get(k) == rs.get(k) for k in keys), tag + ' DRY summary counts equal the real run', '%s vs %s' % (ds, rs))
    check(dry['result'] == real['result'], tag + ' DRY exit code equals the real run (%s)' % real['result'])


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
    c = Ctx()
    c.root, c.out, c.man, c.src0 = root, out, man, src0
    c.src8_0 = tree(read(os.path.join(out, 'src8-0.txt')))
    CUSTOM = {'t07': t_t07, 't08': t_t08, 't09': t_t09, 't14': t_t14, 't19a': t_t19a, 't12e': t_t12e}

    for rd in rounds:
        for t in tests:
            if t in CUSTOM:
                CUSTOM[t](c, rd)
                continue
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
            if 'result' in spec or 'prune' in spec or spec.get('noprune'):
                r2 = parse2(read(os.path.join(out, 'r%d-%s.txt' % (rd, t))))
                if 'result' in spec:
                    check(r2['result'] == spec['result'], tag + ' exit code %d' % spec['result'], 'got %s' % r2['result'])
                if spec.get('noprune'):
                    check(not r2['prune'] and r2['prune_line'] is None,
                          tag + ' PRUNE is off by default: no prune line, nothing removed')
                if 'prune' in spec:
                    check(r2['prune'] == {x.lower() for x in spec['prune']}, tag + ' pruned exactly the expected entries',
                          'got %s want %s' % (sorted(r2['prune']), sorted(spec['prune'])))
                    check(r2['prune_line'] == spec['prune_line'], tag + ' prune line (candidates, files in the target, limit, verdict)',
                          'got %s want %s' % (r2['prune_line'], spec['prune_line']))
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
            if t in ('t13a', 't13b'):
                t_dry(c, rd, t)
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
    if 'src8' in man and any(t in tests for t in ('t08', 't09')):
        cur = host_tree(os.path.join(root, 'src8'))
        want = {k.lower(): (v['size'], v['sha'], v['mtime']) for k, v in man['src8'].items()}
        check(cur == want, 'T04 src8 byte- and date-identical to the fixture (%d files)' % len(want))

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
