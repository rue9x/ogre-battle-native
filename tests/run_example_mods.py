#!/usr/bin/env python3
"""Check the example mods. Usage: run_example_mods.py <repo-root> <ogre-exe> [install-dir]

Always: every mod.ini names files that exist (after running any gen.py) and has a README.md.
Mods with a gen.py that reads the install (pond) are only generated when an install is given.
With an install dir (a real install of the user's own ROM, e.g. OGRE_TEST_INSTALL): link the
data into a temp dir, apply each example alone and run 300 frames headless. The log must say
"applied" and show no error. Without an install the second part is skipped. No ROM is needed.
"""
import configparser, os, shutil, subprocess, sys, tempfile

root, exe = sys.argv[1], sys.argv[2]
install = sys.argv[3] if len(sys.argv) > 3 and sys.argv[3] else None
mods_dir = os.path.join(root, "examples", "mods")
fail = 0
GEN_OUT = {"synth-horn": "horn.wav", "own-intro-tiles": "tiles.png", "pond": "map.tsv", "sfx-retune": "sfx.txt", "new-class-art": ".",
           "new-stage": ["map.tsv", "units.tsv"], "own-backdrop": ["backdrop.tsv", "floor.tsv"]}
NEEDS_INSTALL = {"pond", "sfx-retune", "new-stage"}   # gen.py reads the user's own install (a stage map file must be complete)


def err(msg):
    global fail
    fail += 1
    print("FAIL:", msg)


def prepare(name, dst):
    skip = None
    shutil.copytree(os.path.join(mods_dir, name), dst)
    gen = os.path.join(dst, "gen.py")
    if os.path.exists(gen):
        if name in NEEDS_INSTALL and not install:
            skip = GEN_OUT[name]   # no install to read: the generated file is not checked
        else:
            outs = GEN_OUT[name] if isinstance(GEN_OUT[name], list) else [GEN_OUT[name]]
            args = outs + ([install] if name in NEEDS_INSTALL else [])
            r = subprocess.run([sys.executable, "-I", gen] + args, cwd=dst, capture_output=True, text=True)
            if r.returncode:
                err("%s: gen.py failed: %s" % (name, r.stderr))
    ini = configparser.RawConfigParser(strict=False)
    ini.read(os.path.join(dst, "mod.ini"))
    for sec in ini.sections():
        f = ini.get(sec, "file", fallback=None)
        if f and f != skip and not os.path.exists(os.path.join(dst, f)):
            err("%s: [%s] file %s missing" % (name, sec, f))
    if not os.path.exists(os.path.join(dst, "README.md")):
        err("%s: README.md missing" % name)


names = sorted(d for d in os.listdir(mods_dir) if os.path.isdir(os.path.join(mods_dir, d)))
tmp = tempfile.mkdtemp()
try:
    for n in names:
        prepare(n, os.path.join(tmp, "mods", n))
    if not install:
        print("no install given: checked %d examples statically, game run skipped" % len(names))
        sys.exit(1 if fail else 0)
    for n in names:
        inst = os.path.join(tmp, "inst_" + n)
        os.makedirs(os.path.join(inst, "mods"))
        os.symlink(os.path.join(install, "data"), os.path.join(inst, "data"))
        shutil.copytree(os.path.join(tmp, "mods", n), os.path.join(inst, "mods", n))
        r = subprocess.run([exe, "--data", inst, "--user", os.path.join(inst, "user"), "--headless", "300",
                            "--no-sram"], capture_output=True, text=True, timeout=600)
        log = r.stdout + r.stderr
        ok = r.returncode == 0 and "applied" in log and "error" not in log.lower()
        print("%-18s %s" % (n, "ok (applied, 300 frames)" if ok else "FAIL"))
        if not ok:
            err("%s: rc=%d\n%s" % (n, r.returncode, log[-800:]))
    # all examples together: --check-mods must list every mod and report no error (conflicts are allowed)
    inst = os.path.join(tmp, "inst_all")
    os.makedirs(inst)
    os.symlink(os.path.join(install, "data"), os.path.join(inst, "data"))
    shutil.copytree(os.path.join(tmp, "mods"), os.path.join(inst, "mods"))
    r = subprocess.run([exe, "--data", inst, "--check-mods"], capture_output=True, text=True, timeout=600)
    ok = r.returncode == 0 and "mod check: ok" in r.stdout and all(("(%s)" % n) in r.stdout for n in names) \
         and ("stage: 6 items: new id 30, new id 30 dialogue, new id 30 scripts, new id 30 music, new id 30 towns, new id 30 shops" in r.stdout
              or "new-stage" not in names)   # the new stage and its story parts are listed (OGRE-68, OGRE-71)
    print("%-18s %s" % ("--check-mods", "ok" if ok else "FAIL"))
    if not ok:
        err("--check-mods over all examples: rc=%d\n%s" % (r.returncode, (r.stdout + r.stderr)[-800:]))
finally:
    shutil.rmtree(tmp, ignore_errors=True)
sys.exit(1 if fail else 0)
