#!/usr/bin/env python3
"""tests/day110_test_bench.py - Day 110: `gfxstat bench` prints comparable frame times (std and vmware)."""
import os, re, sys, time
sys.path.insert(0, os.path.dirname(__file__)); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from day43_helpers import Machine
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n, flush=True)
    if not c: fails.append(n); print(x)
for vga in ("std", "vmware"):
    g = Machine(None, "d110" + vga, gui=True, elf="build/kernel.elf", vga=vga, cdrom="lumaos-5.0.iso", hd=False)
    try:
        g.wait_for("Type 'help'", timeout=150); time.sleep(3)
        for run in (1, 2):
            g.line("clear", 1.2); g.line("gfxstat bench", 20.0)
            r = re.findall(r"bench (.+?) +(\d+) us/frame, (\d+) fps", g.screen())
            print(vga, run, [(n.strip(), int(u)) for n, u, f in r])
            check("[%s] four workloads reported, run %d" % (vga, run), len(r) == 4 and all(int(u) > 0 for n, u, f in r), g.screen()[-400:])
        if len(r) == 4:
            check("[%s] pointer move and terminal row are cheaper than a full redraw" % vga, int(r[1][1]) < int(r[0][1]) and int(r[2][1]) < int(r[0][1]), r)
    finally:
        g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
