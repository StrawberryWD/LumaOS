#!/usr/bin/env python3
"""tests/day114_test_splash.py - Day 113-119 Period 2: the boot splash appears (logo tile + bar) and gives way to the
desktop (std and vmware)."""
import os, sys, time
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__)); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from day43_helpers import Machine
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n, flush=True)
    if not c: fails.append(n); print(x)
def is_splash(p):
    im = Image.open(p).convert("RGB")
    if im.size != (800, 450): return False
    corner, logo = im.getpixel((5, 5)), im.getpixel((800 // 2 + 25, 450 // 2 - 60))
    return max(corner) < 40 and logo[2] > 120 and logo[2] > logo[0] + 40
os.makedirs("build-text", exist_ok=True)
for vga in ("std", "vmware"):
    g = Machine(None, "d114" + vga, gui=True, elf="build/kernel.elf", vga=vga, cdrom="lumaos-5.0.iso", hd=False)
    try:
        seen, t0 = False, time.time()
        p = "build-text/d114_%s.png" % vga
        while time.time() - t0 < 60 and not seen:
            g.png(p); seen = is_splash(p)
            if seen: Image.open(p).save("build-text/d114_%s_splash.png" % vga)
        check("[%s] boot splash was on screen" % vga, seen)
        g.wait_for("Type 'help'", timeout=150); time.sleep(3); g.png(p)
        check("[%s] desktop replaced the splash" % vga, not is_splash(p))
        g.line("echo up", 1.5); check("[%s] shell answers after the splash" % vga, "up" in g.screen().split("echo up")[-1])
    finally:
        g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
