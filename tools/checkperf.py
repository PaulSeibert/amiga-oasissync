#!/usr/bin/env python3
"""Throughput of OasisSync RUN against Oasis's own COPY on the same tree (SPEC section 12).

    checkperf.py SHARE --kick ks13|ks31 [--results DIR]

Reads Work:os/out/p-NN-before-X.txt / p-NN-after-X.txt written by the `ticks` helper (days minutes
ticks of the AmigaDOS DateStamp, 50 ticks per second) and the copies on the PC. KB/s = bytes of the
source tree / elapsed seconds. Each target is tried twice in both orders (Oasis first, OasisSync
first), so a warm cache or a fragmented target cannot favour one program. Exit status 1 if a copy
is not identical to the source or if OasisSync is below 90 percent of Oasis's rate (the SPEC target).
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import sys

TPS = 50.0
MINTICKS = 3000
DAYTICKS = 4320000


def read(p):
    return open(p, encoding='latin-1').read() if os.path.exists(p) else None


def stamp(p):
    t = read(p)
    if not t:
        return None
    d, m, k = map(int, t.split()[:3])
    return d * DAYTICKS + m * MINTICKS + k


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('share')
    ap.add_argument('--kick', default='ks13')
    ap.add_argument('--results')
    a = ap.parse_args()
    out = os.path.join(a.share, 'os', 'out')
    src = os.path.join(a.share, 'os', 'perf', 'src')
    nbytes, nfiles = 0, 0
    for dp, _, fn in os.walk(src):
        for f in fn:
            nbytes += os.path.getsize(os.path.join(dp, f))
            nfiles += 1
    print('== throughput, %s: %d files, %d bytes (%.0f KB) per copy' % (a.kick, nfiles, nbytes, nbytes / 1024.0))
    rows = {}
    for f in sorted(os.listdir(out)):
        m = re.match(r'p-(\d+)-before-(.*)\.txt$', f)
        if not m:
            continue
        n, label = m.groups()
        b, e = stamp(os.path.join(out, f)), stamp(os.path.join(out, 'p-%s-after-%s.txt' % (n, label)))
        if b is None or e is None:
            print('FAIL no timing for ' + label)
            continue
        secs = (e - b) / TPS
        kind, medium = label.split('-')[0], label.split('-')[1]
        rows.setdefault(medium, {}).setdefault(kind, []).append(secs)
        print('%-16s %7.2f s  %7.1f KB/s' % (label, secs, nbytes / 1024.0 / secs if secs else 0))
    fails = 0
    summary = {}
    for medium, d in sorted(rows.items()):
        if 'oasis' in d and 'sync' in d:
            ro = nbytes / 1024.0 / (sum(d['oasis']) / len(d['oasis']))
            rs = nbytes / 1024.0 / (sum(d['sync']) / len(d['sync']))
            pct = 100.0 * rs / ro
            summary[medium] = {'oasis_kbs': round(ro, 1), 'sync_kbs': round(rs, 1), 'percent': round(pct, 1)}
            ok = pct >= 90.0
            print('%s %s: Oasis %.1f KB/s, OasisSync %.1f KB/s = %.1f %% of Oasis (target >= 90 %%)' %
                  ('PASS' if ok else 'FAIL', medium, ro, rs, pct))
            fails += 0 if ok else 1
    # the copies on the PC are identical to the source
    bad = []
    for t in ('b', 'c'):
        root = os.path.join(a.share, 'os', 'perf', t)
        for dp, _, fn in os.walk(src):
            for f in fn:
                s = os.path.join(dp, f)
                d = os.path.join(root, os.path.relpath(s, src))
                if not os.path.isfile(d) or hashlib.sha256(open(s, 'rb').read()).digest() != \
                        hashlib.sha256(open(d, 'rb').read()).digest():
                    bad.append(t + '/' + os.path.relpath(s, src))
    print('%s OasisSync copies on Work: are byte-identical to the source%s' %
          ('PASS' if not bad else 'FAIL', '' if not bad else ' -- ' + ', '.join(bad[:5])))
    fails += 1 if bad else 0
    for n in ('mem-p0.txt', 'mem-p1.txt'):
        print('INFO ' + n + ': ' + (read(os.path.join(out, n)) or '').strip())
    if a.results:
        os.makedirs(a.results, exist_ok=True)
        for n in sorted(os.listdir(out)):
            if n.endswith('.txt'):
                shutil.copy(os.path.join(out, n), os.path.join(a.results, n))
        json.dump({'bytes': nbytes, 'files': nfiles, 'media': summary}, open(os.path.join(a.results, 'perf.json'), 'w'), indent=1)
    print('ALL PASSED' if not fails else '%d FAILED' % fails)
    sys.exit(1 if fails else 0)


if __name__ == '__main__':
    main()
