#!/usr/bin/env python3
"""ogre-install --prepare, the setup step RecompLauncher runs (recomplauncher.json).

Without a ROM: a wrong file gives a 'wrong-input game' line, and an empty folder asks for the ROM.
With a ROM (second argument): the install prints progress lines, a second run without the ROM prints
'progress 1 Already built', and stale data without a ROM fails again.
Usage: test_installer_prepare.py OGRE_INSTALL [ROM]
"""
import os, subprocess, sys, tempfile


def run(exe, *args):
    p = subprocess.run([exe, '--prepare', *args], capture_output=True, text=True, timeout=120)
    return p.returncode, p.stdout


def expect(cond, msg, out):
    if not cond:
        print('FAIL:', msg)
        print(out)
        sys.exit(1)


def main():
    exe = sys.argv[1]
    rom = sys.argv[2] if len(sys.argv) > 2 and sys.argv[2] else None
    with tempfile.TemporaryDirectory(prefix='ogre_prepare_') as d:
        dest = os.path.join(d, 'recompdata')
        bad = os.path.join(d, 'bad.sfc')
        with open(bad, 'wb') as f:
            f.write(b'\0' * 1000)
        rc, out = run(exe, '--dest', dest, bad)
        expect(rc != 0 and out.startswith('wrong-input game '), 'wrong ROM is not reported as wrong-input', out)
        rc, out = run(exe, '--dest', dest)
        expect(rc != 0 and 'ROM' in out.splitlines()[-1], 'no ROM and no data must fail and ask for the ROM', out)
        if not rom:
            print('ok (no ROM: valid-ROM part skipped)')
            return
        rc, out = run(exe, '--dest', dest, rom)
        lines = out.splitlines()
        expect(rc == 0 and lines[0].startswith('progress 0 ') and lines[-1] == 'progress 1 Done', 'install', out)
        expect(all(l.startswith('progress ') for l in lines), 'only progress lines on success', out)
        expect(all(os.path.isdir(os.path.join(dest, s)) for s in ('data/base', 'user', 'mods')), 'folders', out)
        rc, out = run(exe, '--dest', dest)
        expect(rc == 0 and out.strip() == 'progress 1 Already built', 'current data without a ROM', out)
        man = os.path.join(dest, 'data', 'base', 'manifest.ini')
        with open(man) as f:
            text = f.read()
        with open(man, 'w') as f:
            f.write(text.replace('format = ', 'format = 9', 1))
        rc, out = run(exe, '--dest', dest)
        expect(rc != 0, 'stale data without a ROM must fail', out)
    print('ok')


main()
