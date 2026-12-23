#!/usr/bin/env python3
"""tests/day105_test_cjkname.py - Day 105: Chinese file names on LMFS. Builds a test CD with Chinese-named files, lists
them in the terminal and opens Explorer; screenshots are saved for review. Rebuilds the normal image afterwards."""
import os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(__file__)); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from day43_helpers import Machine
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
extra = "doc/welcome.txt:中文文件.txt doc/welcome.txt:繁體資料夾/說明.txt doc/welcome.txt:一二三四五六七八九十甲乙.txt"
env = dict(os.environ, LUMA_SYS_EXTRA=extra)
os.makedirs("build-text", exist_ok=True)
try:
    r = subprocess.run(["./build.sh"], env=env, capture_output=True)
    check("test image builds", r.returncode == 0, r.stdout[-2000:])
    g = Machine(None, "d105", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso", hd=False)
    try:
        g.wait_for("Type 'help'", timeout=150); time.sleep(2)
        g.line("ls", 2.5); g.png("build-text/d105_ls.png")
        out = g.screen().encode("latin-1", "replace").decode("utf-8", "replace")
        check("ls prints the Chinese name intact", "中文文件.txt" in out, out[-600:])
        check("long name is cut between characters", "一二三四五六七八九十" in out and "\ufffd" not in out, out[-600:])
        g.line("explorer", 5); g.png("build-text/d105_explorer.png")
    finally:
        g.close()
finally:
    subprocess.run(["./build.sh"], capture_output=True, check=True)
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
