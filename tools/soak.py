#!/usr/bin/env python3
"""Long-run soak test: recompiled build vs interpreter, with crash and hang detection.

Needs the user's ROM (the recompiled build is made from it) and an installed pack, so it is
local only and not part of CI.  For every (start, seed) job it runs the same fuzz script through

  * the interpreter build   (default: build/ogre --interp)
  * the recompiled build    (default: build-recomp/ogre, with --cov)

and compares the per-frame state hash (--hash).  It reports:

  divergence  first frame whose hash differs (with both PCs), or a different frame count
  crash       a non-zero exit or a signal in either run
  timeout     a run that exceeded --timeout seconds (no frame progress)
  hang        the same hash and PC for --stall consecutive frames (the fuzz script keeps
              pressing buttons, so a live game changes state)
  diag        accesses to unmapped system registers and a stopped CPU (--diag)
  coverage    block entries the recompiled build had to interpret that are not yet in coverage/*.txt

usage:
  tools/soak.py --data DIR [--seeds 20] [--frames 50000] [--starts cold,ogre,stage0,world]
                [--states DIR] [-j N] [--out DIR] [--merge-coverage]

Exit status is 0 only if there are no divergences, crashes, timeouts or hangs.
"""
import argparse
import concurrent.futures as cf
import glob
import os
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STATE_FILES = {"ogre": "ogre.state", "stage0": "stage0-start.state", "world": "worldmap.state"}


def read_hashes(path):
    """Return list of (hash, pc) per frame from a --hash output file."""
    out = []
    with open(path, errors="replace") as f:
        for line in f:
            p = line.split()
            if len(p) >= 3 and p[2].startswith("pc="):
                out.append((p[1], p[2][3:]))
    return out


def run_one(cmd, outfile, timeout):
    """Run cmd, stdout to outfile. Returns (rc, stderr_text, seconds); rc 'timeout' on timeout."""
    t0 = time.time()
    with open(outfile, "w") as o:
        try:
            r = subprocess.run(cmd, stdout=o, stderr=subprocess.PIPE, timeout=timeout)
            rc, err = r.returncode, r.stderr.decode(errors="replace")
        except subprocess.TimeoutExpired as e:
            rc, err = "timeout", (e.stderr or b"").decode(errors="replace")
    return rc, err, time.time() - t0


def find_stall(hs, n):
    """First (start_frame, length) of a run of >= n identical (hash, pc) frames, else None."""
    run = 1
    for i in range(1, len(hs)):
        if hs[i] == hs[i - 1]:
            run += 1
            if run == n:
                return i - n + 1, hs[i]
        else:
            run = 1
    return None


def job(args, start, seed, work):
    key = f"{start}-s{seed}"
    res = {"key": key, "start": start, "seed": seed, "issues": [], "diag": [], "newcov": set()}
    script = os.path.join(work, key + ".script")
    first = 1000 if start == "cold" else 60
    with open(script, "w") as f:
        subprocess.run([sys.executable, os.path.join(ROOT, "tools", "fuzzscript.py"), str(seed), str(args.frames),
                        str(first)], stdout=f, check=True)
    common = ["--headless", str(args.frames), "--script", script, "--hash", "--diag", "--no-sram",
              "--data", args.data]
    if start != "cold":
        common += ["--load-state", os.path.join(args.states, STATE_FILES[start])]
    cov = os.path.join(work, key + ".cov")
    ha, hb = os.path.join(work, key + ".interp.txt"), os.path.join(work, key + ".recomp.txt")
    ua, ub = os.path.join(work, key + ".ui"), os.path.join(work, key + ".ur")
    rc_a, err_a, ta = run_one([args.interp_bin, "--interp", "--user", ua] + common, ha, args.timeout)
    rc_b, err_b, tb = run_one([args.recomp_bin, "--cov", cov, "--user", ub] + common, hb, args.timeout)
    res["secs"] = round(ta + tb, 1)
    for name, rc, err in (("interp", rc_a, err_a), ("recomp", rc_b, err_b)):
        if rc == "timeout":
            res["issues"].append(f"timeout: {name} run exceeded {args.timeout}s")
        elif rc != 0:
            tail = err.strip().splitlines()[-1][:120] if err.strip() else ""
            res["issues"].append(f"crash: {name} exit {rc}" + (f" (signal {-rc})" if rc < 0 else "")
                                 + (": " + tail if tail else ""))
        for line in err.splitlines():
            if line.startswith("diag:"):
                res["diag"].append(f"{name} {line[6:]}")
    a, b = read_hashes(ha), read_hashes(hb)
    res["frames"] = min(len(a), len(b))
    for i in range(res["frames"]):
        if a[i] != b[i]:
            res["issues"].append(f"divergence: frame {i}: interp {a[i][0]} pc={a[i][1]}, recomp {b[i][0]} pc={b[i][1]}")
            break
    else:
        if len(a) != len(b):
            res["issues"].append(f"divergence: frame count interp {len(a)} vs recomp {len(b)}")
        elif len(a) < args.frames and not res["issues"]:
            res["issues"].append(f"crash: only {len(a)} of {args.frames} frames ran")
    st = find_stall(b, args.stall)
    if st:
        res["issues"].append(f"hang: state frozen from frame {st[0]} (hash {st[1][0]} pc={st[1][1]}) for >= {args.stall} frames")
    if os.path.exists(cov):
        with open(cov) as f:
            res["newcov"] = {l.strip() for l in f if l.strip()}
    for p in (ua, ub):
        shutil.rmtree(p, ignore_errors=True)
    if not res["issues"]:  # keep hash logs only for failing jobs
        for p in (ha, hb):
            os.unlink(p)
    return res


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--data", required=True, help="install directory (has data/base from ogre-install)")
    ap.add_argument("--seeds", type=int, default=20, help="seeds per start (default 20)")
    ap.add_argument("--seed-base", type=int, default=1, help="first seed (default 1)")
    ap.add_argument("--frames", type=int, default=50000)
    ap.add_argument("--starts", default="cold,ogre,stage0,world", help="cold boot and/or save states")
    ap.add_argument("--states", default=ROOT, help="directory holding ogre.state, stage0-start.state, worldmap.state")
    ap.add_argument("--interp-bin", default=os.path.join(ROOT, "build", "ogre"))
    ap.add_argument("--recomp-bin", default=os.path.join(ROOT, "build-recomp", "ogre"))
    ap.add_argument("-j", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    ap.add_argument("--timeout", type=int, default=1800, help="seconds per run (default 1800)")
    ap.add_argument("--stall", type=int, default=3000, help="frames of identical state that count as a hang")
    ap.add_argument("--out", default="soak-report", help="report directory")
    ap.add_argument("--merge-coverage", action="store_true", help="append new blocks to coverage/soak.txt")
    args = ap.parse_args()

    starts = args.starts.split(",")
    for s in starts:
        if s != "cold" and s not in STATE_FILES:
            ap.error(f"unknown start {s}")
        if s != "cold" and not os.path.exists(os.path.join(args.states, STATE_FILES[s])):
            ap.error(f"missing state file {STATE_FILES[s]} in {args.states}")
    for b in (args.interp_bin, args.recomp_bin):
        if not os.path.exists(b):
            ap.error(f"missing binary {b}")
    os.makedirs(args.out, exist_ok=True)
    work = tempfile.mkdtemp(prefix="soak-", dir=args.out)

    known = set()
    for p in glob.glob(os.path.join(ROOT, "coverage", "*.txt")):
        with open(p) as f:
            known |= {l.strip().upper() for l in f if l.strip()}

    jobs = [(s, args.seed_base + i) for s in starts for i in range(args.seeds)]
    results = []
    t0 = time.time()
    with cf.ThreadPoolExecutor(args.j) as ex:
        futs = [ex.submit(job, args, s, seed, work) for s, seed in jobs]
        for fu in cf.as_completed(futs):
            r = fu.result()
            results.append(r)
            print(f"{r['key']:>14}  {r['frames']:>6} frames  {r['secs']:>6}s  "
                  + ("ok" if not r["issues"] else "; ".join(r["issues"])), flush=True)
    results.sort(key=lambda r: (starts.index(r["start"]), r["seed"]))

    newcov = set()
    for r in results:
        newcov |= {k.upper() for k in r["newcov"]}
    newcov -= known
    cov_path = os.path.join(args.out, "new-coverage.txt")
    with open(cov_path, "w") as f:
        f.write("".join(k + "\n" for k in sorted(newcov)))
    if args.merge_coverage and newcov:
        with open(os.path.join(ROOT, "coverage", "soak.txt"), "a") as f:
            f.write("".join(k + "\n" for k in sorted(newcov)))

    bad = [r for r in results if r["issues"]]
    kinds = {k: sum(1 for r in results for i in r["issues"] if i.startswith(k)) for k in
             ("divergence", "crash", "timeout", "hang")}
    diag = {}
    for r in results:
        for d in r["diag"]:
            diag.setdefault(d.split(" first")[0], []).append(r["key"])
    lines = [
        "# Soak report",
        f"jobs: {len(results)} ({len(starts)} starts x {args.seeds} seeds), {args.frames} frames each, "
        f"{sum(r['frames'] for r in results)} frames compared",
        f"starts: {', '.join(starts)}; seeds {args.seed_base}..{args.seed_base + args.seeds - 1}",
        f"divergences: {kinds['divergence']}  crashes: {kinds['crash']}  timeouts: {kinds['timeout']}  "
        f"hangs: {kinds['hang']}",
        f"coverage: {len(newcov)} block entries not in coverage/*.txt (written to {cov_path})",
        f"wall time: {round(time.time() - t0)}s",
        "",
    ]
    for r in bad:
        lines.append(f"{r['key']}: " + "; ".join(r["issues"]))
    if diag:
        lines.append("")
        lines.append("diagnostics (unmapped register accesses, stopped CPU):")
        for d, ks in sorted(diag.items()):
            lines.append(f"  {d}  in {len(ks)} job(s), e.g. {ks[0]}")
    lines.append("")
    lines.append("result: " + ("FAIL" if bad else "PASS"))
    rep = "\n".join(lines) + "\n"
    with open(os.path.join(args.out, "report.txt"), "w") as f:
        f.write(rep)
    print("\n" + rep)
    if not bad:
        shutil.rmtree(work, ignore_errors=True)
    else:
        print(f"failing hash logs kept in {work}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
