#!/usr/bin/env python3
"""tests/run_all.py - the weekly full regression: every tests/dayNN_test_*.py, one after another (they share user-out/ and QEMU sockets,
so never in parallel). Needs nothing built beforehand except what day79_test_cleanbuild.py builds itself (it runs first and leaves
text, CHS and GUI builds in place, GUI last).
    python3 tests/run_all.py [-t SECONDS] [pattern ...]      logs: ../regress/<test>.log, summary: ../regress/SUMMARY.txt
"""
import glob, os, subprocess, sys, time
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
args = sys.argv[1:]; limit = 900
if args[:1] == ["-t"]: limit = int(args[1]); args = args[2:]
tests = sorted(glob.glob("tests/day*_test_*.py"), key=lambda p: (os.path.basename(p) != "day79_test_cleanbuild.py", p))
if args: tests = [t for t in tests if any(a in t for a in args)]
os.makedirs("build-text", exist_ok=True); os.makedirs("../regress", exist_ok=True)
res = []
os.makedirs("build-text", exist_ok=True)
for t in tests:
    name = os.path.basename(t)[:-3]; t0 = time.time()
    subprocess.run("pkill -f qemu-system", shell=True, stderr=subprocess.DEVNULL)
    try:
        p = subprocess.run([sys.executable, t], capture_output=True, text=True, timeout=limit)
        out, rc = p.stdout + p.stderr, p.returncode
    except subprocess.TimeoutExpired as e:
        out, rc = (e.stdout or b"").decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or ""), -9
        out += "\nTIMEOUT after %ds" % limit
    open("../regress/%s.log" % name, "w").write(out)
    nfail = sum(1 for l in out.splitlines() if l.startswith("FAIL") or "FAILED" in l[:8])
    ok = rc == 0 and nfail == 0 and "Traceback" not in out and "TIMEOUT" not in out
    res.append((name, ok, rc, nfail, int(time.time() - t0)))
    line = "%-40s %s rc=%d fails=%d %ds" % (name, "PASS" if ok else "FAIL", rc, nfail, res[-1][4])
    print(line, flush=True)
    open("../regress/SUMMARY.txt", "a").write(line + "\n")
bad = [r[0] for r in res if not r[1]]
print("\n%d/%d passed" % (len(res) - len(bad), len(res)))
if bad: print("FAILED:", " ".join(bad))
sys.exit(1 if bad else 0)
