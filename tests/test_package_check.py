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
print('ok')
