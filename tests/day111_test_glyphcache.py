#!/usr/bin/env python3
"""tests/day111_test_glyphcache.py - Day 111: text redraw speed. Fills the terminal with text, then runs `gfxstat bench`
(English 8x9 terminal and Chinese 8x16 terminal). Prints the numbers; compare with the previous build's run."""
import os, re, sys, time
sys.path.insert(0, os.path.dirname(__file__)); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from day43_helpers import Machine
fails = []
def bench(g):
    for _ in range(12): g.line("echo The quick brown fox jumps over the lazy dog 0123456789 abcdefghij", 0.8)
    g.line("gfxstat bench", 22.0)
    return {n.strip(): int(u) for n, u in re.findall(r"bench (.+?) +(\d+) us/frame", g.screen())}
for vga in (sys.argv[1:] or ["std", "vmware"]):
    g = Machine(None, "d111" + vga, gui=True, elf="build/kernel.elf", vga=vga, cdrom="lumaos-5.0.iso", hd=False)
    try:
        g.wait_for("Type 'help'", timeout=150); time.sleep(3)
        for mode in ("en", "zh"):
            if mode == "zh": g.line("ui zh", 2.0)
            r = bench(g); print(vga, mode, r, flush=True)
            if len(r) != 4: fails.append(vga + mode); print(g.screen()[-400:])
    finally:
        g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
