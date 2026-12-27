#!/usr/bin/env python3
"""tests/day108_test_clip.py - Day 108: clipped redraw. `gfxstat check` draws every partial frame a second time in full and
counts rows that differ (bad rows) and changes outside the dirty rectangles (missed). Both must be 0, also in the cases
Day 107 did not cover. usage: day108_test_clip.py [std|vmware]"""
import os, re, sys, time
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
def click(g, x, y):
    move(g, x, y); g.send("mouse_button 1", 0.2); time.sleep(0.4); g.send("mouse_button 0", 0.2); time.sleep(0.8)
def result(g):
    g.line("clear", 1.2); g.line("gfxstat", 2.0); s = g.screen()      # screen() is the terminal's current content
    m = re.findall(r"clip: (\d+) partial frames, (\d+) bad rows", s)
    if not m: return None                                           # the command never reached the terminal
    return int(m[-1][0]), int(m[-1][1]), int(re.findall(r"(\d+) missed", s)[-1])
def scenario(g, vga, name, fn):
    g.line("gfxstat reset", 1.5); fn(); r = result(g)
    check("[%s] %s (partial, bad rows, missed) = %s" % (vga, name, r), bool(r) and r[0] > 0 and r[1] == 0 and r[2] == 0, g.screen()[-400:])
for vga in (sys.argv[1:] or ["std", "vmware"]):
    g = Machine(None, "d108" + vga, gui=True, elf="build/kernel.elf", vga=vga, cdrom="lumaos-5.0.iso", hd=False)
    try:
        g.wait_for("Type 'help'", timeout=150); time.sleep(3)
        g.line("gfxstat check", 1.0)
        def typing():
            for c in ("echo one", "ls Public/App", "clear", "echo two"): g.line(c, 1.5)
        def wheel():
            [g.line("ls Public/App", 1.5) for _ in range(3)]; move(g, 400, 300)
            for dz in (1, 1, 1, -1, -1): g.send("mouse_move 0 0 %d" % dz, 0.3); time.sleep(0.4)
        def programs():
            g.line("version", 2.5); move(g, 420, 200); move(g, 600, 350); g.key("q"); time.sleep(2)
        def editor():
            g.line("write d108.txt", 2.0); g.type("hello"); time.sleep(1); g.key("esc"); time.sleep(1); g.key("n"); time.sleep(1.5)
        def resolution():
            g.line("resolution 1024x768", 3.0); g.line("echo big", 1.5); g.line("resolution 800x450", 3.0)
        def overlap():                       # Settings under Info: drag, change stacking order, close both
            click(g, 24, 232); click(g, 24, 186)
            move(g, 450, 42); g.send("mouse_button 1", 0.2); time.sleep(0.4)
            for x, y in ((470, 70), (500, 120), (420, 100)): move(g, x, y); time.sleep(0.3)
            g.send("mouse_button 0", 0.2); time.sleep(0.6); g.png("build-text/d108_overlap_%s.png" % vga)
            check("[%s] two windows are open over the terminal" % vga, read_sym(g, "uw_zn") == 1)
            click(g, 100, 48); move(g, 200, 80); click(g, 378, 48); click(g, 300, 200); g.key("q"); time.sleep(2)
            g.key("ctrl-t"); time.sleep(1)
        def settings():                      # dock position, desktop icons, minimise and restore of the Settings window
            click(g, 24, 232); click(g, 362, 122); click(g, 269, 148); move(g, 400, 420); move(g, 500, 430)
            check("[%s] the clicks switched desktop icons on and moved the dock" % vga,
                  read_sym(g, "g_show_desktop_icons") == 1 and read_sym(g, "g_dock_pos") != 0)
            click(g, 354, 48); move(g, 300, 200)
        for name, fn in (("typing", typing), ("wheel scroll", wheel), ("program window", programs), ("write editor", editor),
                         ("resolution", resolution), ("overlapping windows", overlap),
                         ("dock / icons / minimise", settings)):
            scenario(g, vga, name, fn)
        g.png("build-text/d108_%s.png" % vga)
    finally:
        g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
