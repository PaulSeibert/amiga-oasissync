#!/usr/bin/env python3
"""Write the startup-sequence of the OasisSync test disk (AmigaDOS 1.3 syntax).

    mkstartup.py [--tests t01,t02,...] [--rounds 1,2] [--perf]

Every test runs "oasissync RUN" with its output in Work:os/out/rN-tNN.txt, then dumps the target
tree (rN-tNN-tree.txt) and the SOURCE tree again (rN-tNN-src.txt: T04, the source must never
change). Oasis's own "CMD TREE" is the dumper (path|size|protection|days/min/ticks|comment) and
"CMD MEM" the memory probe. Redirection must follow the command name on 1.3.
"""
import re
import sys

W = 'Work:os'
OUT = W + '/out'

# test id -> (source drawer, target drawer under the round, label)
TESTS = {
    't01': ('src', 't01', 'T01 empty target'),
    't02': ('src', 't01', 'T02 re-run (idempotence)'),
    't03': ('src', 't03', 'T03 source newer / equal / older, conflict, tolerance'),
    't05': ('src', 't05', 'T05 icons follow their files'),
    't06': ('src/names', 't06', 'T06 names (30 ok, 31+ skipped)'),
    't10': ('src', 't10', 'T10 crash recovery'),
    # M2 (SPEC section 11)
    't11': ('src', 't11', 'T11 prune is off by default'),
    't12a': ('src', 't12a', 'T12 prune on, under the MAXPRUNE brake'),
    't12b': ('src', 't12b', 'T12 prune on, over the default brake: skipped'),
    't12c': ('src', 't12c', 'T12 prune on, MAXPRUNE 20 lifts the brake'),
    't12d': ('src', 't12d', 'T12 MAXPRUNE 0 prunes nothing'),
    't12e': ('src', 't12e', 'T12 no prune after an aborted copy phase'),
    't13a': ('src', 't13a', 'T13 DRY report equals the real run (under the brake)'),
    't13b': ('src', 't13b', 'T13 DRY report equals the real run (over the brake)'),
    't07': ('src', 't07', 'T07 write-protected target (read-only volume)'),
    't08': ('src8', 't08', 'T08 disk full (floppy), temp removed, retry succeeds'),
    't09': ('src', 't09a', 'T09 interrupted copy (ABORTAFTER), no temp left'),
    't14': ('src', 't14', 'T14 volume missing, no requester'),
    't19a': ('src', 't19a', 'T19a the engine allocates nothing per file (AllocMem count)'),
}
# extra RUN arguments of the generic tests
ARGS = {'t11': '', 't12a': 'PRUNE', 't12b': 'PRUNE', 't12c': 'PRUNE MAXPRUNE 20', 't12d': 'PRUNE MAXPRUNE 0',
        't12e': 'ABORTAFTER 2 PRUNE', 't13a': 'PRUNE', 't13b': 'PRUNE'}


def perf():
    """throughput: Oasis's own COPY and OasisSync RUN on the same tree, timed with `ticks`, the two
    orders (Oasis first / OasisSync first) on a Work: target and on RAM:"""
    P = W + '/perf'
    L = ['failat 21', 'echo >%s/start.txt "boot ok"' % OUT,
         'oasis >%s/mem-p0.txt CMD MEM' % OUT]
    n = [0]

    def step(label, cmd):
        n[0] += 1
        L.append('ticks >%s/p-%02d-before-%s.txt' % (OUT, n[0], label))
        L.append(cmd.replace('>OUT', '>%s/p-%02d-%s.txt' % (OUT, n[0], label)))
        L.append('ticks >%s/p-%02d-after-%s.txt' % (OUT, n[0], label))

    L.append('oasis >%s/p-mk.txt CMD MAKEDIR RAM:o1' % OUT)
    L.append('oasis >%s/p-mk2.txt CMD MAKEDIR RAM:o2' % OUT)
    # Work: (the host folder) as the target
    step('oasis-work-a', 'oasis >OUT CMD COPY %s/src TO %s/a' % (P, P))
    step('sync-work-b', 'oasissync >OUT RUN %s/src %s/b' % (P, P))
    step('sync-work-c', 'oasissync >OUT RUN %s/src %s/c' % (P, P))
    step('oasis-work-d', 'oasis >OUT CMD COPY %s/src TO %s/d' % (P, P))
    # RAM: as the target
    step('oasis-ram-a', 'oasis >OUT CMD COPY %s/src TO RAM:o1' % P)
    step('sync-ram-b', 'oasissync >OUT RUN %s/src RAM:s1' % P)
    step('sync-ram-c', 'oasissync >OUT RUN %s/src RAM:s2' % P)
    step('oasis-ram-d', 'oasis >OUT CMD COPY %s/src TO RAM:o2' % P)
    L.append('oasis >%s/p-tree-w.txt CMD TREE %s/b' % (OUT, P))
    L.append('oasis >%s/p-tree-ram.txt CMD TREE RAM:s2' % OUT)
    L.append('oasis >%s/p-tree-src.txt CMD TREE %s/src' % (OUT, P))
    L.append('oasis >%s/mem-p1.txt CMD MEM' % OUT)
    L.append('echo >%s/done.txt "done"' % OUT)
    sys.stdout.write('\n'.join(L) + '\n')


def t19():
    """T19 bisection: AvailMem after every single stage (each stage alone), two rounds. The stages run
    in an order where each first-use cost lands in exactly one stage: the OS commands first
    (Rename, Delete, FileNote, Protect), then OasisSync alone, then its first copy, replace."""
    T = W + '/t19'
    L = ['failat 21', 'echo >%s/start.txt "boot ok"' % OUT]
    n = [0]

    def mem(label):
        n[0] += 1
        L.append('oasis >%s/t19-%02d-%s.txt CMD MEM' % (OUT, n[0], label))

    mem('base')
    mem('base-again')                       # does running oasis itself change AvailMem?
    L.append('oasis >%s/t19-ram.txt CMD MAKEDIR RAM:t19' % OUT)
    mem('ram-touched')
    for r in (1, 2):
        R = '%s/r%d' % (T, r)
        L.append('rename %s/x1 %s/x2' % (R, R)); mem('r%d-os-rename' % r)
        L.append('delete %s/x2' % R); mem('r%d-os-delete' % r)
        L.append('filenote %s/x3 "a note"' % R); mem('r%d-os-filenote' % r)
        L.append('protect %s/x3 rw' % R); mem('r%d-os-protect' % r)
        L.append('oasissync >%s/t19-r%d-usage.txt' % (OUT, r)); mem('r%d-sync-usage' % r)
        L.append('oasissync >%s/t19-r%d-empty.txt RUN %s/src0 %s/e' % (OUT, r, T, R)); mem('r%d-sync-run-empty' % r)
        L.append('oasissync >%s/t19-r%d-one.txt RUN %s/src1 %s/o' % (OUT, r, T, R)); mem('r%d-sync-one-file' % r)
        L.append('oasissync >%s/t19-r%d-again.txt RUN %s/src1 %s/o' % (OUT, r, T, R)); mem('r%d-sync-same-file-again' % r)
        L.append('oasissync >%s/t19-r%d-replace.txt RUN %s/src1 %s/p' % (OUT, r, T, R)); mem('r%d-sync-replace-bak' % r)
        L.append('oasissync >%s/t19-r%d-replace2.txt RUN %s/src1 %s/q' % (OUT, r, T, R)); mem('r%d-sync-replace-old-bak' % r)
    # part B: the same engine with only RAM: involved (no host folder handler), three rounds
    L.append('oasis >%s/t19-ramcopy.txt CMD COPY %s/src TO RAM:' % (OUT, W)); mem('ram-b-setup')
    for r in (1, 2, 3):
        L.append('oasis >%s/t19-ramdir.txt CMD MAKEDIR RAM:r%d' % (OUT, r)); mem('ram-b-r%d-makedir' % r)
        L.append('oasissync >%s/t19-ramb%d-a.txt RUN RAM:src RAM:r%d/a' % (OUT, r, r)); mem('ram-b-r%d-copy' % r)
        L.append('oasissync >%s/t19-ramb%d-b.txt RUN RAM:src RAM:r%d/a' % (OUT, r, r)); mem('ram-b-r%d-again' % r)
        L.append('oasissync >%s/t19-ramb%d-c.txt RUN RAM:src RAM:r%d/c' % (OUT, r, r)); mem('ram-b-r%d-copy-2' % r)
        L.append('oasis >%s/t19-ramdel.txt CMD DELETE RAM:r%d FORCE' % (OUT, r)); mem('ram-b-r%d-delete' % r)
    mem('end')
    L.append('echo >%s/done.txt "done"' % OUT)
    sys.stdout.write('\n'.join(L) + '\n')


def tree(dst, name):
    return 'oasis >%s/%s.txt CMD TREE %s' % (OUT, name, dst)


def emit(r, t):
    """the commands of test t in round r (output files r<round>-<test>[-what].txt)"""
    n = 'r%d-%s' % (r, t)
    T = '%s/r%d' % (W, r)
    src = W + '/src'
    L = []
    if t == 't07':        # ROV: is mounted read-only by the emulator: every write must be refused
        L += ['oasissync >%s/%s-a.txt RUN %s ROV:t07a' % (OUT, n, src),       # the target drawer exists
              'oasissync >%s/%s-b.txt RUN %s ROV:t07b' % (OUT, n, src),       # it does not: CreateDir fails
              tree('ROV:', n + '-rotree')]
    elif t == 't08':      # a floppy that cannot hold the source: disk full, then room is made and the retry runs
        L += ['oasis >%s/%s-setup.txt CMD COPY %s/filler.bin TO DF1:' % (OUT, n, W),
              'oasissync >%s/%s-a.txt RUN %s/src8 DF1:os8' % (OUT, n, W),
              tree('DF1:', n + '-a-tree'),
              'oasis >%s/%s-free.txt CMD DELETE DF1:filler.bin FORCE' % (OUT, n),
              'oasissync >%s/%s-b.txt RUN %s/src8 DF1:os8' % (OUT, n, W),
              tree('DF1:', n + '-b-tree'),
              'oasis >%s/%s-clean.txt CMD DELETE DF1:os8 FORCE' % (OUT, n),
              tree('DF1:', n + '-clean-tree'),
              tree(W + '/src8', n + '-src8')]
    elif t == 't09':      # the break is raised after n buffer blocks: a small file, then inside a big one, then a retry
        L += ['oasissync >%s/%s-a.txt RUN %s %s/t09a ABORTAFTER 3' % (OUT, n, src, T),
              tree(T + '/t09a', n + '-a-tree'),
              'oasissync >%s/%s-b.txt RUN %s/src8 %s/t09b ABORTAFTER 6' % (OUT, n, W, T),
              tree(T + '/t09b', n + '-b-tree'),
              'oasissync >%s/%s-c.txt RUN %s/src8 %s/t09b' % (OUT, n, W, T),
              tree(T + '/t09b', n + '-c-tree'),
              tree(W + '/src8', n + '-src8')]
    elif t == 't14':      # volumes that are not there (Ghost: does not exist, DF2: has no disk)
        L += ['oasissync >%s/%s-a.txt RUN Ghost:src %s/t14' % (OUT, n, T),
              'oasissync >%s/%s-b.txt RUN %s Ghost:t14' % (OUT, n, src),
              'oasissync >%s/%s-c.txt RUN DF2:src %s/t14' % (OUT, n, T),
              'oasissync >%s/%s-d.txt RUN %s DF2:t14' % (OUT, n, src),
              tree(T + '/t14', n + '-tree')]
    elif t == 't19a':     # the same engine built with an AllocMem counter: one allocation for the whole run
        L += ['oasissync-count >%s/%s.txt RUN %s %s/t19a' % (OUT, n, src, T),
              tree(T + '/t19a', n + '-tree')]
    else:
        s, d, _ = TESTS[t]
        a = ARGS.get(t, '')
        dst = '%s/%s' % (T, d)
        if t in ('t13a', 't13b'):                      # DRY first: it must change nothing and say what the run does
            L += [tree(dst, n + '-before'),
                  'oasissync >%s/%s-dry.txt RUN %s/%s %s DRY %s' % (OUT, n, W, s, dst, a),
                  tree(dst, n + '-drytree')]
        L.append('oasissync >%s/%s.txt RUN %s/%s %s %s' % (OUT, n, W, s, dst, a))
        L.append(tree(dst, n + '-tree'))
    L.append(tree(src, n + '-src'))
    return L


def memeach(lines):
    """insert an AvailMem dump after every command that touches the file system, so the stage that
    loses memory can be named (T19 bisection of the real test sequence)"""
    out, n = [], 0
    for ln in lines:
        out.append(ln)
        w = ln.split()
        if not w or w[0] in ('failat', 'echo'):
            continue
        m = re.search(r'>\S*/([^/ ]+?)\.txt', ln)
        label = re.sub(r'[^a-z0-9-]', '-', (m.group(1) if m else ' '.join(w[:2])).lower())
        n += 1
        out.append('oasis >%s/t19-%03d-%s.txt CMD MEM' % (OUT, n, label))
    return out


def main():
    a = sys.argv[1:]
    if '--perf' in a:
        return perf()
    if '--t19' in a:
        return t19()
    tests = a[a.index('--tests') + 1].split(',') if '--tests' in a else list(TESTS)
    rounds = [int(x) for x in a[a.index('--rounds') + 1].split(',')] if '--rounds' in a else [1, 2]
    L = ['failat 21',
         'echo >%s/start.txt "boot ok"' % OUT,
         # metadata only the Amiga can set (FileNote / Protect): comments and protection bits
         'filenote %s/src/readme.txt "Read me first"' % W,
         'filenote %s/src/sub "A drawer comment"' % W,
         'filenote %s/src/sub/a.txt "Keep the note"' % W,
         'protect %s/src/locked.txt rw' % W]
    for r in rounds:
        if 't03' in tests:
            L.append('protect %s/r%d/t03/locked.txt rw' % (W, r))
    L += ['oasis >%s/src8-0.txt CMD TREE %s/src8' % (OUT, W),
          'oasis >%s/src0.txt CMD TREE %s/src' % (OUT, W),
          'oasis >%s/mem0.txt CMD MEM' % OUT]
    for r in rounds:
        for t in tests:
            L += emit(r, t)
        L.append('oasis >%s/mem-r%d.txt CMD MEM' % (OUT, r))
    L.append('echo >%s/done.txt "done"' % OUT)
    if '--memeach' in a:
        L = memeach(L)
    sys.stdout.write('\n'.join(L) + '\n')


if __name__ == '__main__':
    main()
