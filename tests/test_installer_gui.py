#!/usr/bin/env python3
"""ogre-install window, driven headless (SDL dummy video driver, OGRE_INSTALL_* test hooks).

Usage: test_installer_gui.py ogre-install [ROM]
Always: a dropped wrong file shows an error and writes nothing; the idle and error screens are
written as PNG; --no-gui and the console path still work. With ROM (the user's own file, never in
the repo): a dropped ROM, with and without a copier header, installs and verifies, and the pack is
identical to what the command line writes.
"""
import filecmp, os, struct, subprocess, sys, tempfile, zlib

exe = os.path.abspath(sys.argv[1])
rom = os.path.abspath(sys.argv[2]) if len(sys.argv) > 2 and sys.argv[2] else None


def png_size(path):
    with open(path, 'rb') as f:
        d = f.read()
    assert d[:8] == b'\x89PNG\r\n\x1a\n', path
    return struct.unpack('>II', d[16:24])


def png_pixels(path):
    d = open(path, 'rb').read()
    pos, idat = 8, b''
    while pos < len(d):
        n, = struct.unpack('>I', d[pos:pos + 4])
        if d[pos + 4:pos + 8] == b'IDAT':
            idat += d[pos + 8:pos + 8 + n]
        pos += 12 + n
    return zlib.decompress(idat)


def gui(tmp, dest, drop=None, shot='s', extra=None):
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', OGRE_INSTALL_DEST=dest,
               OGRE_INSTALL_SHOT=os.path.join(tmp, shot))
    env.pop('OGRE_INSTALL_PLAY', None)
    if drop:
        env['OGRE_INSTALL_DROP'] = drop
    r = subprocess.run([exe], env=env, cwd=tmp, timeout=300, capture_output=True, text=True)
    assert r.returncode == 0, (r.returncode, r.stderr)


def same_tree(a, b):
    cmp = filecmp.dircmp(a, b)
    if cmp.left_only or cmp.right_only or cmp.funny_files:
        return False
    _, mismatch, errors = filecmp.cmpfiles(a, b, cmp.common_files, shallow=False)
    return not mismatch and not errors and all(same_tree(os.path.join(a, d), os.path.join(b, d)) for d in cmp.common_dirs)


with tempfile.TemporaryDirectory() as tmp:
    # wrong file: error screen, nothing written
    bad = os.path.join(tmp, 'bad.sfc')
    with open(bad, 'wb') as f:
        f.write(os.urandom(100000))
    dest = os.path.join(tmp, 'd_bad')
    os.mkdir(dest)
    shot = os.path.join(tmp, 'bad')
    gui(tmp, dest, bad, 'bad')
    assert os.listdir(dest) == [], os.listdir(dest)
    assert png_size(shot + '-idle.png') == (640, 360)
    assert png_size(shot + '-error.png') == (640, 360)
    assert png_pixels(shot + '-idle.png') != png_pixels(shot + '-error.png')
    assert not os.path.exists(shot + '-done.png')

    # a folder is refused too
    dest = os.path.join(tmp, 'd_dir')
    os.mkdir(dest)
    gui(tmp, dest, tmp, 'dir')
    assert os.path.exists(os.path.join(tmp, 'dir-error.png')) and os.listdir(dest) == []

    # console path: a bad file given on the command line fails there, never in a window
    nd = os.path.join(tmp, 'd_cli')
    r = subprocess.run([exe, bad, '--no-gui', '--dest', nd], capture_output=True, text=True, timeout=60,
                       env=dict(os.environ, SDL_VIDEODRIVER='dummy'))
    assert r.returncode == 1 and r.stderr.startswith('error: '), r.stderr
    assert not os.path.exists(nd)

    if rom:
        cli = os.path.join(tmp, 'cli')
        r = subprocess.run([exe, rom, '--dest', cli], capture_output=True, text=True, timeout=300)
        assert r.returncode == 0 and 'Verified. Install complete.' in r.stdout, r.stdout + r.stderr

        # valid ROM dropped
        dest = os.path.join(tmp, 'g_ok')
        gui(tmp, dest, rom, 'ok')
        assert os.path.exists(os.path.join(tmp, 'ok-done.png')) and not os.path.exists(os.path.join(tmp, 'ok-error.png'))
        assert os.path.isdir(os.path.join(dest, 'user')) and os.path.isdir(os.path.join(dest, 'mods'))
        assert same_tree(os.path.join(dest, 'data'), os.path.join(cli, 'data'))

        # headered ROM dropped
        hdr = os.path.join(tmp, 'hdr.sfc')
        with open(hdr, 'wb') as f:
            f.write(b'\0' * 512 + open(rom, 'rb').read())
        dest = os.path.join(tmp, 'g_hdr')
        gui(tmp, dest, hdr, 'hdr')
        assert os.path.exists(os.path.join(tmp, 'hdr-done.png'))
        assert same_tree(os.path.join(dest, 'data'), os.path.join(cli, 'data'))

        # right ROM with one changed byte: rejected, nothing written
        mod = os.path.join(tmp, 'mod.sfc')
        d = bytearray(open(rom, 'rb').read())
        d[0x1000] ^= 1
        open(mod, 'wb').write(d)
        dest = os.path.join(tmp, 'g_mod')
        os.mkdir(dest)
        gui(tmp, dest, mod, 'mod')
        assert os.path.exists(os.path.join(tmp, 'mod-error.png')) and os.listdir(dest) == []
print('ok')
