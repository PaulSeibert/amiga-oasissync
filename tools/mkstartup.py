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


def main():
    a = sys.argv[1:]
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
