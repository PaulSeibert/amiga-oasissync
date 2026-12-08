#!/usr/bin/env python3
"""Write the startup-sequence of the OasisSync test disk (AmigaDOS 1.3 syntax).

    mkstartup.py [--tests t01,t02,...] [--rounds 1,2] [--perf]

Every test runs "oasissync RUN" with its output in Work:os/out/rN-tNN.txt, then dumps the target
tree (rN-tNN-tree.txt) and the SOURCE tree again (rN-tNN-src.txt: T04, the source must never
change). Oasis's own "CMD TREE" is the dumper (path|size|protection|days/min/ticks|comment) and
"CMD MEM" the memory probe. Redirection must follow the command name on 1.3.
"""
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
}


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


def main():
    a = sys.argv[1:]
    if '--perf' in a:
        return perf()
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
    L += ['oasis >%s/src0.txt CMD TREE %s/src' % (OUT, W),
          'oasis >%s/mem0.txt CMD MEM' % OUT]
    for r in rounds:
        for t in tests:
            s, d, _ = TESTS[t]
            n = 'r%d-%s' % (r, t)
            L.append('oasissync >%s/%s.txt RUN %s/%s %s/r%d/%s' % (OUT, n, W, s, W, r, d))
            L.append('oasis >%s/%s-tree.txt CMD TREE %s/r%d/%s' % (OUT, n, W, r, d))
            L.append('oasis >%s/%s-src.txt CMD TREE %s/src' % (OUT, n, W))
        L.append('oasis >%s/mem-r%d.txt CMD MEM' % (OUT, r))
    L.append('echo >%s/done.txt "done"' % OUT)
    sys.stdout.write('\n'.join(L) + '\n')


if __name__ == '__main__':
    main()
