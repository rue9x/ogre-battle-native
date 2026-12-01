#!/usr/bin/env python3
"""A dialogue block grown past 8449 unpacked bytes (OGRE-84). Usage: run_long_block_check.py <ogre-exe> <install-dir> <state-dir>

Needs a real install and ogre.state in <state-dir> (not in the repo), so CTest registers it only when OGRE_TEST_INSTALL and
OGRE_TEST_STATE are set. The mod is examples/mods/long-block: block 148 (item descriptions, 200 strings) with strings 1..40
rewritten, about 10 KB unpacked, stored uncompressed. Game routine 05:9E85 (A = block - 117, X = string id) runs with `--call`;
it returns the string address in A:X and the run prints 32 bytes there (`mem:`). Checks:
  * string 1 (rewritten, early in the block) shows the mod's text;
  * string 200 lies past byte 8449 of the unpacked data (its address is more than 8449 bytes after the block's start) and
    shows the same bytes as in a run without the mod, as does string 100 (an original string of the block);
  * a second call of the same block gives the same answers;
  * block 117, which the mod leaves alone, still unpacks to 7E:D028 and reads like the run without the mod.
"""
import os, re, shutil, subprocess, sys, tempfile

exe, inst, sdir = sys.argv[1:4]
here = os.path.dirname(os.path.abspath(__file__))
fail = 0
tmp = tempfile.mkdtemp()


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


def run(name, mod, calls):
    root = os.path.join(tmp, name)
    os.makedirs(os.path.join(root, "mods"))
    os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(root, "data"))
    if mod:
        shutil.copytree(os.path.join(here, "..", "examples", "mods", "long-block"), os.path.join(root, "mods", "long-block"))
    a = [exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--interp", "--headless", "560",
         "--load-state", os.path.join(sdir, "ogre.state")]
    for i, c in enumerate(calls):
        a += ["--poke16", "%d:1666=255" % (299 + 40 * i), "--call", "%d:05:9E85:%X:%X" % (300 + 40 * i, c[0] - 117, c[1])]   # cache emptied (a call that unpacks a block takes about 25 frames): the buffer 7E:D028 is also used for graphics
    r = subprocess.run(a, capture_output=True, text=True, timeout=600)
    out = re.findall(r"call-ret A=(\w+) X=(\w+) .* mem:((?: \w\w){32})", r.stderr)
    if len(out) != len(calls):
        print(r.stdout, r.stderr[-2000:])
        return None
    return [(int(b, 16) & 0xFF, int(x, 16), bytes.fromhex(m)) for b, x, m in out]


calls = [(148, 1), (148, 100), (148, 200), (148, 1), (148, 200), (117, 1)]
base = run("base", False, calls)
mod = run("mod", True, calls)
if not base or not mod:
    check(False, "calls ran")
    sys.exit(1)
check(mod[0][2].startswith(b"Mod item 1\r"), "string 1 shows the mod's text: %r" % mod[0][2][:12])
check(mod[1][2] == base[1][2], "string 100 is the original text")
check(mod[2][2] == base[2][2] and mod[2][2].startswith(b'"'), "string 200 is the original text: %r" % mod[2][2][:14])
# the block starts 4 bytes before its offset table; string 1 follows the table of 200 words
table = 200 * 2
check(mod[0][0] == mod[2][0] != 0x7E and mod[2][1] - mod[0][1] > 0 and mod[2][1] - (mod[0][1] - table) > 8449,
      "string 200 is %d bytes into the unpacked data (bank %02X)" % (mod[2][1] - (mod[0][1] - table), mod[2][0]))
check(mod[3] == mod[0] and mod[4] == mod[2], "a second call gives the same strings")
check(base[0][0] == 0x7E and mod[5] == base[5] and mod[5][0] == 0x7E, "block 117 is unpacked as before")
sys.exit(1 if fail else 0)
