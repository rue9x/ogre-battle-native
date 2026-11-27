#!/usr/bin/env python3
"""Write sfx.txt: the sound effect text from YOUR install (data/base/audio/sfx.txt) with effect 68 (the sound
the menus play on confirm) raised from c5 to g5. The text is exported from your ROM, so it is made at run
time and never stored in the repo.
Usage: gen.py OUT INSTALL_DIR      (INSTALL_DIR holds data/base; default: two levels up from this script)"""
import os, re, sys

out = sys.argv[1] if len(sys.argv) > 1 else "sfx.txt"
inst = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..")
text = open(os.path.join(inst, "data", "base", "audio", "sfx.txt")).read()
rec = re.search(r"^sfx 68 (\w+)$", text, re.M).group(1)                 # record of effect 68
track = re.search(r"^%s:\n  record (\w+)" % rec, text, re.M).group(1)   # its only track
m = re.search(r"^%s:\n(.*?)^  end$" % track, text, re.M | re.S)
text = text[:m.start()] + m.group(0).replace("note c5", "note g5") + text[m.end():]
open(out, "w").write(text)
