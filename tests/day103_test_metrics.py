#!/usr/bin/env python3
"""tests/day103_test_metrics.py - Day 103: one text metric (GUI_TEXT_Y) for every control. Static check that no control
computes its own offset, then a QEMU check that the version window opens and a screenshot is saved for review."""
import os, re, sys, time
sys.path.insert(0, os.path.dirname(__file__)); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from day43_helpers import Machine
fails = []
def check(n, c, x=""):
    print((("PASS " if c else "FAIL ") + n)); 
    if not c: fails.append(n); print(x)
for f in ("kernel/gui/window1.c", "kernel/gui/window2.c"):
    bad = [l.strip() for l in open(f, encoding="utf-8") if re.search(r"gui_(ui_|draw_)?text\w*\(.*(_H|\bch) - [89]\) / 2", l) or re.search(r"gui_ui_text\(.*py \+ 4", l)]
    check("%s: controls use GUI_TEXT_Y" % f, not bad, bad)
os.makedirs("build-text", exist_ok=True)
g = Machine(None, "d103", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso", hd=False)
try:
    g.wait_for("Type 'help'", timeout=150); time.sleep(2)
    g.line("version", 3.5); g.png("build-text/d103_version.png")
    check("version window screenshot saved", os.path.exists("build-text/d103_version.png"))
finally:
    g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
