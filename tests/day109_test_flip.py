#!/usr/bin/env python3
"""tests/day109_test_flip.py - Day 109: partial flip. `gfxstat verify` counts pixels where the screen copy differs from the
back buffer after each partial flip (must be 0). Then, with the VM stopped, the real screen (screendump) is compared with
the back buffer: every palette index must map to exactly one colour (catches a missing SVGA UPDATE).
usage: day109_test_flip.py [std|vmware]"""
import os, re, sys, time
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__)); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from day43_helpers import Machine, read_sym
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n, flush=True)
    if not c: fails.append(n); print(x)
def move(g, tx, ty):
    for _ in range(40):
        dx, dy = tx - read_sym(g, "mouse_x"), ty - read_sym(g, "mouse_y")
        if abs(dx) <= 2 and abs(dy) <= 2: return
        g.send("mouse_move %d %d" % (max(-60, min(60, dx)), max(-60, min(60, dy))), 0.05); time.sleep(0.1)
def button(g, b): g.send("mouse_button %d" % b, 0.2); time.sleep(0.5)
def screen_matches(g, tag):
    raw, png = os.path.abspath("build-text/d109_%s.raw" % tag), "build-text/d109_%s.png" % tag
    g.send("stop", 0.3)
    try:
        g.send("pmemsave 0x300000 %d \"%s\"" % (800 * 450, raw), 0.8); g.png(png)
    finally:
        g.send("cont", 0.3)
    idx, rgb = open(raw, "rb").read(), list(Image.open(png).convert("RGB").getdata())
    seen, bad = {}, 0
    for i, c in zip(idx, rgb):
        if seen.setdefault(i, c) != c: bad += 1
    return len(idx) == len(rgb) == 800 * 450 and len(seen) > 4 and bad == 0, (len(idx), len(rgb), len(seen), bad)
for vga in (sys.argv[1:] or ["std", "vmware"]):
    g = Machine(None, "d109" + vga, gui=True, elf="build/kernel.elf", vga=vga, cdrom="lumaos-5.0.iso", hd=False)
    try:
        g.wait_for("Type 'help'", timeout=150); time.sleep(3)
        g.line("gfxstat verify", 1.0); g.line("gfxstat reset", 1.5)
        for c in ("echo one", "ls Public/App", "echo two"): g.line(c, 1.5)
        for x, y in ((400, 300), (24, 186), (300, 10), (500, 350)): move(g, x, y); time.sleep(0.8)
        ok, info = screen_matches(g, vga + "_typing"); check("[%s] screen equals back buffer after typing and pointer moves" % vga, ok, info)
        move(g, 300, 31); button(g, 1); move(g, 360, 90); move(g, 420, 130); button(g, 0); time.sleep(1)
        ok, info = screen_matches(g, vga + "_drag"); check("[%s] screen equals back buffer after dragging a window" % vga, ok, info)
        g.line("version", 2.5); move(g, 600, 350); g.key("q"); time.sleep(2)
        g.line("resolution 1024x768", 3.0); g.line("resolution 800x450", 3.0); g.line("echo back", 1.5)
        ok, info = screen_matches(g, vga + "_modes"); check("[%s] screen equals back buffer after a window and mode switches" % vga, ok, info)
        g.line("clear", 1.2); g.line("gfxstat", 2.0); s = g.screen()
        p = re.findall(r"clip: (\d+) partial", s); b = re.findall(r"flip: (\d+) bad pixels", s)
        check("[%s] partial frames %s, bad pixels %s" % (vga, p[-1:], b[-1:]), bool(p) and int(p[-1]) > 0 and b[-1] == "0", s)
    finally:
        g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
