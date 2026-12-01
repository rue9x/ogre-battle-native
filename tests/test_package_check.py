import os, sys, tempfile
sys.path.insert(0, os.path.join(sys.argv[1], 'tools'))
import check_package as cp

with tempfile.TemporaryDirectory() as d:
    def w(rel, data=b'x'):
        p = os.path.join(d, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'wb') as f:
            f.write(data)
    w('pkg/README.md')
    w('pkg/ogre', b'\x7fELF clean')
    n, bad = cp.check(d)
    assert n == 2 and not bad, bad
    for rel, data in (('pkg/ogre.sfc', b'x'), ('pkg/user/a.txt', b'x'), ('pkg/s.state', b'x'),
                      ('pkg/data/base/pack.ini', b'x'), ('pkg/rc_00.c', b'x'),
                      ('pkg/ogre2', b'..rc_table_80..'), ('pkg/blob', b'\0' * 0x180000)):
        w(rel, data)
    n, bad = cp.check(d)
    assert len({b[0] for b in bad}) == 7, bad
    import zipfile
    def mkzip(name, extra=()):
        z = os.path.join(d, name)
        with zipfile.ZipFile(z, 'w') as f:
            f.writestr('ogre-0/ogre.exe', b'MZ clean')
            f.writestr('ogre-0/SDL2.dll', b'MZ sdl')
            for n, data in extra:
                f.writestr(n, data)
        return z
    n, bad = cp.check(mkzip('ok.zip'))
    assert n == 2 and not bad, bad
    n, bad = cp.check(mkzip('bad.zip', [('ogre-0/ogre.sfc', b'x')]))
    assert n == 3 and len(bad) == 1, bad
    n, bad = cp.check(mkzip('bad2.zip', [('ogre-0/ogre2.exe', b'..rc_table_80..')]))
    assert len(bad) == 1, bad
print('ok')
