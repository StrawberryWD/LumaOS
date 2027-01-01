#!/usr/bin/env python3
"""tests/day112_test_limits.py - Day 112: window limit and dock positions. (helpers as in day112_test_soak.py) Random (seeded) rounds of windows, mouse, themes, languages, modes.
After every round: the shell still answers, no bad rows / bad pixels / missed changes, every program window closes and the
free page frames return to the baseline.  usage: day112_test_soak.py std|vmware SEED [verify|check] [SECONDS]"""
import os, random, re, sys, time
sys.path.insert(0, os.path.dirname(__file__)); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from day43_helpers import Machine, read_sym
def move(g, tx, ty):
    for _ in range(30):
        dx, dy = tx - read_sym(g, "mouse_x"), ty - read_sym(g, "mouse_y")
        if abs(dx) <= 3 and abs(dy) <= 3: return
        g.send("mouse_move %d %d" % (max(-90, min(90, dx)), max(-90, min(90, dy))), 0.04); time.sleep(0.06)
def button(g, b): g.send("mouse_button %d" % b, 0.1); time.sleep(0.25)
def state(g):
    g.line("clear", 0.8); g.line("gfxstat", 1.5); s = g.screen()
    m = re.search(r"mem: (\d+) free frames, (\d+) program windows", s)
    if not m: return None
    return {"free": int(m[1]), "wins": int(m[2]), "missed": int(re.findall(r"(\d+) missed", s)[-1]),
            "rows": int(re.findall(r"(\d+) bad rows", s)[-1]), "pix": int(re.findall(r"(\d+) bad pixels", s)[-1])}
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n, flush=True)
    if not c: fails.append(n); print(x)
def click(g, x, y): move(g, x, y); button(g, 1); button(g, 0); time.sleep(0.5)
def clean(s): return s and not (s["missed"] or s["rows"] or s["pix"])
for vga in (sys.argv[1:] or ["std", "vmware"]):
    g = Machine(None, "d112l" + vga, gui=True, elf="build/kernel.elf", vga=vga, cdrom="lumaos-5.0.iso", hd=False)
    try:
        g.wait_for("Type 'help'", timeout=150); time.sleep(3)
        g.line("gfxstat verify", 1.0); base = state(g)
        peak = 0
        for i in range(10):                       # more programs than there are window slots
            g.line("version", 1.8); peak = max(peak, read_sym(g, "uw_zn")); click(g, 300, 31)    # back to the terminal
        s = state(g)
        check("[%s] window limit: %d opened at most, shell still answers" % (vga, peak), 0 < peak <= 8 and clean(s), s)
        click(g, 762, 31)                          # minimise the terminal, then close every program window
        for _ in range(16):
            if read_sym(g, "uw_zn") == 0: break
            g.key("ctrl-c"); time.sleep(1.5)
        g.key("ctrl-t"); time.sleep(1.0); s = state(g)
        check("[%s] all closed, page frames back to %d" % (vga, base["free"]), clean(s) and s["wins"] == 0 and s["free"] >= base["free"] - 8, s)
        for name, x, want in (("right", 313, 2), ("hidden", 357, 3)):
            click(g, 776 if read_sym(g, "g_dock_pos") == 2 else 24, 232)      # the gear icon moves with the dock
            click(g, x, 148); time.sleep(1.0); pos = read_sym(g, "g_dock_pos")
            for px, py in ((400, 300), (790, 200), (10, 200), (400, 440)): move(g, px, py)
            g.png("build-text/d112_dock_%s_%s.png" % (name, vga))
            click(g, 378, 48); g.key("ctrl-t"); time.sleep(1.0); g.line("echo dock " + name, 1.5); s = state(g)
            check("[%s] dock %s (g_dock_pos=%d): screen consistent" % (vga, name, pos), pos == want and clean(s), (pos, s))
    finally:
        g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
