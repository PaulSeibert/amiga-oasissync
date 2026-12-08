#!/usr/bin/env python3
"""T21: the ERROR_* values in OasisSync's error table equal dos/dos.h of the build toolchain.

    check-errors.py [--selftest]

Reads src/errtab.c (entries of the form  { 221, "ERROR_DISK_FULL", ES_STOPJOB }, ), fetches the
dos/dos.h the compiler really uses (the nix13 setup uses ndk13-include; read out of the toolchain
image with docker, or from $DOS_H if set), and checks
  - every entry's number equals the #define in the header,
  - every ERROR_* named in SPEC section 4's table is in our table (nothing forgotten),
  - the table has no duplicate numbers or names.
--selftest feeds a table with a wrong value and a missing entry and expects the check to catch both.
"""
import os
import re
import subprocess
import sys

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
IMAGE = os.environ.get('AGK_TOOLCHAIN_IMAGE', 'amigadev/crosstools:m68k-amigaos')
HDR = '/opt/m68k-amigaos/m68k-amigaos/ndk13-include/dos/dos.h'


def header():
    if os.environ.get('DOS_H'):
        return open(os.environ['DOS_H'], encoding='latin-1').read()
    return subprocess.run(['docker', 'run', '--rm', IMAGE, 'cat', HDR], check=True,
                          capture_output=True).stdout.decode('latin-1')


def defines(hdr):
    return {m.group(1): int(m.group(2)) for m in re.finditer(r'#define\s+(ERROR_\w+)\s+(\d+)', hdr)}


def table(src):
    return [(int(n), name) for n, name in re.findall(r'\{\s*(\d+)\s*,\s*"(ERROR_\w+)"\s*,', src)]


def spec_names():
    spec = open(os.path.join(root, 'docs', 'SPEC.md'), encoding='utf-8').read()
    sec = spec.split('### Error handling by AmigaDOS error')[1].split('## 5.')[0]
    return sorted(set(re.findall(r'ERROR_[A-Z_]+', sec)))


def run(src, hdr, spec):
    bad = []
    tab = table(src)
    d = defines(hdr)
    if not tab:
        bad.append('no entries found in the error table')
    for n, name in tab:
        if name not in d:
            bad.append('%s is not in dos.h' % name)
        elif d[name] != n:
            bad.append('%s is %d in our table but %d in dos.h' % (name, n, d[name]))
    names = [name for _, name in tab]
    nums = [n for n, _ in tab]
    if len(set(names)) != len(names) or len(set(nums)) != len(nums):
        bad.append('duplicate name or number in the table')
    for s in spec:
        if s not in names:
            bad.append('%s (SPEC section 4) is missing from the table' % s)
    return bad, len(tab)


def main():
    hdr = header()
    spec = spec_names()
    if '--selftest' in sys.argv:
        good = open(os.path.join(root, 'src', 'errtab.c'), encoding='latin-1').read()
        wrong = good.replace('{ 221, "ERROR_DISK_FULL"', '{ 212, "ERROR_DISK_FULL"')
        missing = re.sub(r'\{\s*225\s*,\s*"ERROR_NOT_A_DOS_DISK"[^\n]*\n', '', good)
        b1, _ = run(wrong, hdr, spec)
        b2, _ = run(missing, hdr, spec)
        ok = any('ERROR_DISK_FULL is 212' in x for x in b1) and any('NOT_A_DOS_DISK' in x for x in b2)
        print('%s selftest: a wrong value and a missing entry are %s' % ('PASS' if ok else 'FAIL',
                                                                     'caught' if ok else 'NOT caught'))
        sys.exit(0 if ok else 1)
    p = os.path.join(root, 'src', 'errtab.c')
    if not os.path.exists(p):
        print('FAIL src/errtab.c does not exist (T21)')
        sys.exit(1)
    bad, n = run(open(p, encoding='latin-1').read(), hdr, spec)
    for b in bad:
        print('FAIL ' + b)
    if not bad:
        print('PASS T21: %d ERROR_* values equal dos/dos.h (%s); all %d names of SPEC section 4 are covered'
              % (n, 'toolchain ndk13-include', len(spec)))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
