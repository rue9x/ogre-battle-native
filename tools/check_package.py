#!/usr/bin/env python3
"""Check a release package (tarball, zip or directory) for forbidden content.

Fails on ROM images, save files and states, installed game data, generated recompiled code,
ROM-sized files, and binaries that embed recompiled blocks (symbols rc_table_XX).
Usage: check_package.py PKG.tar.gz|PKG.zip|DIR
"""
import os, sys, tarfile, zipfile

BAD_EXT = {'.sfc', '.smc', '.srm', '.state', '.fig', '.swc'}
ROM_SIZES = (0x180000, 0x180200)   # 12 Mbit, with and without copier header
MAX_SIZE = 32 * 1024 * 1024


def check_member(name, size, read):
    """Return a list of problems for one file. read() returns its bytes."""
    probs = []
    norm = '/' + name.replace('\\', '/')
    base = os.path.basename(norm)
    if os.path.splitext(base)[1].lower() in BAD_EXT:
        probs.append('forbidden extension')
    if base == 'interp.c' or (base.startswith('rc_') and base.endswith('.c')):
        probs.append('generated code')
    if '/data/base/' in norm or '/user/' in norm:
        probs.append('installed game data or user dir')
    if size in ROM_SIZES:
        probs.append('ROM-sized file')
    if size > MAX_SIZE:
        probs.append('file too large')
    elif size:
        if b'rc_table_' in read():
            probs.append('embeds recompiled blocks')
    return probs


def walk_tar(path):
    with tarfile.open(path) as t:
        for m in t:
            if m.isfile():
                yield m.name, m.size, (lambda m=m: t.extractfile(m).read())


def walk_zip(path):
    with zipfile.ZipFile(path) as z:
        for i in z.infolist():
            if not i.is_dir():
                yield i.filename, i.file_size, (lambda i=i: z.read(i))


def walk_dir(path):
    for root, _, files in os.walk(path):
        for f in files:
            p = os.path.join(root, f)
            yield os.path.relpath(p, path), os.path.getsize(p), (lambda p=p: open(p, 'rb').read())


def check(path):
    walker = walk_dir if os.path.isdir(path) else walk_zip if path.lower().endswith('.zip') else walk_tar
    bad, n = [], 0
    for name, size, read in walker(path):
        n += 1
        bad += [(name, p) for p in check_member(name, size, read)]
    return n, bad


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    n, bad = check(sys.argv[1])
    for name, p in bad:
        print('BAD: %s: %s' % (name, p))
    print('%d files checked, %d problems' % (n, len(bad)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
