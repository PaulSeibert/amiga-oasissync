#!/usr/bin/env python3
"""T19 bisection report: the AvailMem change caused by every single stage (tests/results/KICK-t19).

    checkt19.py SHARE --kick ks13|ks31 --results DIR

Reads SHARE/os/out/t19-NN-label.txt ("chip N fast N total N", written by Oasis CMD MEM after each
stage) and prints, per stage, the change against the stage before. Prints the table and always exits 0:
it is a measurement, the conclusion is written in docs/DEVELOPMENT.md.
"""
import argparse
import os
import re
import shutil


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('share')
    ap.add_argument('--kick', default='ks13')
    ap.add_argument('--results')
    a = ap.parse_args()
    out = os.path.join(a.share, 'os', 'out')
    rows = []
    for n in sorted(os.listdir(out)):
        m = re.match(r't19-(\d+)-(.*)\.txt$', n)
        if m:
            w = open(os.path.join(out, n), encoding='latin-1').read().split()
            if len(w) >= 6:
                rows.append((int(m.group(1)), m.group(2), int(w[1]), int(w[3]), int(w[5])))
    print('== T19 bisection, %s: AvailMem change per stage (bytes, negative = memory lost)' % a.kick)
    print('%-3s %-28s %9s %9s %9s' % ('#', 'stage', 'chip', 'fast', 'total'))
    prev = None
    for no, label, chip, fast, total in rows:
        d = ('', '', '') if prev is None else (chip - prev[0], fast - prev[1], total - prev[2])
        flag = '  <--' if prev and any(d) else ''
        print('%-3d %-28s %9s %9s %9s%s' % (no, label, d[0], d[1], d[2], flag))
        prev = (chip, fast, total)
    print('stages: %d' % len(rows))
    if a.results:
        os.makedirs(a.results, exist_ok=True)
        for n in sorted(os.listdir(out)):
            if n.startswith('t19-') and n.endswith('.txt'):
                shutil.copy(os.path.join(out, n), os.path.join(a.results, n))


if __name__ == '__main__':
    main()
