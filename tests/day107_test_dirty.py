#!/usr/bin/env python3
"""tests/day107_test_dirty.py - Day 107: the GUI records dirty rectangles. Host unit test of the list, then a QEMU run
(std and vmware) where `gfxstat` must report 0 changed pixels outside the recorded rectangles, and not every frame full."""
import os, re, subprocess, sys, tempfile, time
sys.path.insert(0, os.path.dirname(__file__)); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from day43_helpers import Machine, read_sym
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
src = r'''#include <stdio.h>
#include <assert.h>
#include "dirty.h"
int main(void) {
    dirty_reset(800, 450); dirty_add(10, 10, 10, 10); dirty_add(20, 10, 10, 10);
    assert(dirty_area() == 200 && dirty_covers(29, 19) && !dirty_covers(30, 10));       /* touching: merged */
    dirty_add(-5, -5, 8, 8); assert(dirty_covers(0, 0) && dirty_area() == 209);
    dirty_add(900, 0, 10, 10); dirty_add(1, 1, 0, 5); assert(dirty_area() == 209);
    for (int i = 0; i < 20; i++) dirty_add(100 + i * 30, 200, 4, 4);
    assert(dirty_is_full());
    dirty_reset(800, 450); dirty_add(0, 0, 800, 300); assert(dirty_is_full());          /* > 60 % */
    puts("ALL PASS"); return 0; }
'''
with tempfile.TemporaryDirectory() as d:
    open(d + "/t.c", "w").write(src)
    subprocess.run(["gcc", "-Ikernel/gui", d + "/t.c", "kernel/gui/dirty.c", "-o", d + "/t"], check=True)
    check("rectangle list unit test", subprocess.run([d + "/t"]).returncode == 0)
def count(g): return len(re.findall(r"dirty: \d+ frames", g.screen()))
def stats(g):
    n = count(g); g.line("gfxstat", 2.0)
    m = re.findall(r"dirty: (\d+) frames, (\d+) full, (\d+)k pixels, (\d+) missed", g.screen())
    return tuple(map(int, m[-1])) if count(g) > n else None      # None: the command never reached the terminal
def move_to(g, tx, ty):
    for _ in range(40):
        dx, dy = tx - read_sym(g, "mouse_x"), ty - read_sym(g, "mouse_y")
        if abs(dx) <= 2 and abs(dy) <= 2: return
        g.send("mouse_move %d %d" % (max(-60, min(60, dx)), max(-60, min(60, dy))), 0.05); time.sleep(0.1)
def button(g, b): g.send("mouse_button %d" % b, 0.2); time.sleep(0.5)
def run(g, c):
    if isinstance(c, tuple):
        if c[0] == "move": move_to(g, c[1], c[2]); time.sleep(0.4)
        else: button(g, c[1])
    elif c.startswith("KEY "): g.key(c[4:]); time.sleep(2.0)
    else: g.line(c, 2.5)
for vga in ("std", "vmware"):
    g = Machine(None, "d107" + vga, gui=True, elf="build/kernel.elf", vga=vga, cdrom="lumaos-5.0.iso", hd=False)
    try:
        g.wait_for("Type 'help'", timeout=150); time.sleep(3)
        g.line("gfxstat check", 1.0)      # DAY108: redraw fully after each partial frame, so `missed` still means something
        for name, cmds in (("idle and typing", ["echo one", "echo two"]),
                           ("program windows", ["version", "KEY q", "info", "KEY q", "explorer", "KEY ctrl-c"]),
                           ("theme and language", ["theme dark", "theme light", "lang zh-TW", "lang zh-CN", "ui en", "ui zh"]),
                           ("mouse: hover, menu, drag", [("move", 400, 300), ("move", 18, 70), ("move", 18, 200), ("move", 150, 10),
                               ("btn", 1), ("btn", 0), ("move", 150, 40), ("move", 150, 60), ("move", 500, 300), ("btn", 1), ("btn", 0),
                               ("move", 760, 31), ("move", 300, 31), ("btn", 1), ("move", 360, 90), ("btn", 0), ("move", 420, 200)])):
            g.line("gfxstat reset", 1.5)
            for c in cmds: run(g, c)
            s = stats(g)
            check("[%s] %s: no change outside the dirty rectangles %s" % (vga, name, s), bool(s) and s[3] == 0, g.screen()[-500:])
            if name == "idle and typing":
                check("[%s] most frames are partial" % vga, bool(s) and s[1] * 2 < s[0], s)
    finally:
        g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
