"""tests/day79_test_cleanbuild.py - Day 79: Clean Build
    python3 tests/day79_test_cleanbuild.py      (rebuilds everything from scratch, GUI and text variants)
  * the kernel is compiled with -Wall -Wextra: zero warnings in the GUI build, the text-mode build and the CHS-loader build
  * user programs + libluma (tools/build_user.sh, also -Wall -Wextra): zero warnings
  * no leftover debug markers (DEBUG / DBG / [dbg] / TODO / FIXME) in kernel/ and user/
  * the GUI build is rebuilt last so lumaos-5.0.iso is the GUI one
"""
import subprocess, sys, os, re, shutil
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
def build(env_extra, tag):
    for d in ("build", "build-text", "user-out"): shutil.rmtree(d, ignore_errors=True)
    p = subprocess.run(["./build.sh"], env=dict(os.environ, **env_extra), capture_output=True, text=True)
    out = p.stdout + p.stderr
    w = [l for l in out.splitlines() if "warning:" in l]
    check("%s build succeeds" % tag, p.returncode == 0, out[-500:])
    check("%s build: zero warnings (-Wall -Wextra, kernel and user programs)" % tag, not w, "\n".join(w[:10]))
for tag, env in (("text-mode", {"LUMAOS_TEXT": "1"}), ("CHS-loader", {"LUMAOS_FORCE_CHS": "1"}), ("GUI", {})):
    build(env, tag)
bad = subprocess.run(r"grep -rnE 'DEBUG|DBG|\[dbg\]|TODO|FIXME' kernel user --include=*.c --include=*.h --include=*.asm | grep -v 'errno.h'",
                     shell=True, capture_output=True, text=True).stdout
check("no leftover debug markers in kernel/ and user/", not bad.strip(), bad[:500])
check("kernel.bin below the 512 KB limit", os.path.getsize("build/kernel.bin") < 524288)
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
