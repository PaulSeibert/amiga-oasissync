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
    mem('end')
    L.append('echo >%s/done.txt "done"' % OUT)
    sys.stdout.write('\n'.join(L) + '\n')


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
    if '--memeach' in a:
        L = memeach(L)
    sys.stdout.write('\n'.join(L) + '\n')


if __name__ == '__main__':
    main()
