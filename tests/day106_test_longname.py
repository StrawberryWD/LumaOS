#!/usr/bin/env python3
"""tests/day106_test_longname.py - Day 106: names up to 55 bytes survive readdir whole and can be opened: `cp -r` walks a
folder holding a 55-byte Chinese name and the copy lists the same name. Rebuilds the normal image afterwards."""
import os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(__file__)); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from day43_helpers import Machine
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
name = "长" * 17 + ".txt"                       # 17 * 3 + 4 = 55 bytes
assert len(name.encode()) == 55
env = dict(os.environ, LUMA_SYS_EXTRA="doc/welcome.txt:Public/cjk/" + name)
try:
    r = subprocess.run(["./build.sh"], env=env, capture_output=True)
    check("test image builds", r.returncode == 0, r.stdout[-2000:])
    g = Machine(None, "d106", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso", hd=False)
    try:
        g.wait_for("Type 'help'", timeout=150); time.sleep(2)
        g.line("cp -r Public/cjk Public/out", 4); g.line("clear", 1.5); g.line("ls -l Public/out", 3)
        out = g.screen().encode("latin-1", "replace").decode("utf-8", "replace")
        tail = out[out.rfind("ls -l Public/out"):]
        check("copy of a 55-byte Chinese name exists with its full name and size", name in tail and "956" in tail, tail[-600:])
    finally:
        g.close()
finally:
    subprocess.run(["./build.sh"], capture_output=True, check=True)
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
