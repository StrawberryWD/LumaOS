#!/usr/bin/env python3
"""tests/day112_test_soak.py - Day 112: GUI soak test. Random (seeded) rounds of windows, mouse, themes, languages, modes.
After every round: the shell still answers, no bad rows / bad pixels / missed changes, every program window closes and the
free page frames return to the baseline.  usage: day112_test_soak.py std|vmware SEED [verify|check] [SECONDS]"""
import os, random, re, sys, time
sys.path.insert(0, os.path.dirname(__file__)); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from day43_helpers import Machine, read_sym
vga, seed = (sys.argv[1] if len(sys.argv) > 1 else "std"), int(sys.argv[2]) if len(sys.argv) > 2 else 1
mode = sys.argv[3] if len(sys.argv) > 3 else "verify"
secs = int(sys.argv[4]) if len(sys.argv) > 4 else 200
rnd = random.Random(seed)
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
def act_programs(g):
    for p in rnd.sample(["version", "info", "explorer", "help"], rnd.randint(1, 3)):
        g.line(p, 2.0); break                                    # the new window takes the keyboard
    for _ in range(rnd.randint(1, 4)): move(g, rnd.randint(80, 780), rnd.randint(40, 420))
    if rnd.random() < 0.7:
        move(g, rnd.randint(250, 450), 42); button(g, 1); move(g, rnd.randint(150, 600), rnd.randint(40, 250)); button(g, 0)
    for _ in range(rnd.randint(0, 3)): g.send("mouse_move 0 0 %d" % rnd.choice((-1, 1)), 0.2)
def act_commands(g):
    for c in rnd.sample(["theme dark", "theme light", "lang zh-TW", "lang zh-CN", "ui en", "ui zh", "ls", "ls Public/App",
                         "echo soak", "clear", "resolution"], rnd.randint(2, 5)): g.line(c, 1.0)
def act_editor(g):
    g.line("write soak.txt", 1.5); g.type("soak test"); time.sleep(0.5); g.key("esc"); time.sleep(0.5); g.key("n"); time.sleep(1.0)
def act_modes(g):
    g.line("resolution %s" % rnd.choice(("640x480", "1024x768", "1280x720")), 2.5); g.line("ls", 1.0); g.line("resolution 800x450", 2.5)
def act_mouse(g):
    for _ in range(8):
        move(g, rnd.randint(70, 790), rnd.randint(40, 440)); 
        if rnd.random() < 0.4: g.send("mouse_move 0 0 %d" % rnd.choice((-1, 1)), 0.2)
    move(g, 24, rnd.choice((36, 232))); time.sleep(1.0); move(g, 400, 300)     # hover the dock (tooltip)
fails, rounds = [], 0
g = Machine(None, "d112%s%d" % (vga, seed), gui=True, elf="build/kernel.elf", vga=vga, cdrom="lumaos-5.0.iso", hd=False)
try:
    g.wait_for("Type 'help'", timeout=150); time.sleep(3)
    g.line("gfxstat %s" % mode, 1.0); base = state(g); start = time.time(); log = []
    assert base, "no gfxstat output at start"
    while time.time() - start < secs and not fails:
        act = rnd.choice((act_programs, act_programs, act_commands, act_editor, act_modes, act_mouse))
        log.append(act.__name__[4:]); act(g)
        for _ in range(6):
            if read_sym(g, "uw_zn") == 0: break
            g.key("ctrl-c"); time.sleep(1.5)
        if read_sym(g, "uw_zn"):          # a program window is hidden behind the focused terminal: minimise the terminal
            move(g, 762, 31); button(g, 1); button(g, 0); time.sleep(0.5)
            for _ in range(6):
                if read_sym(g, "uw_zn") == 0: break
                g.key("ctrl-c"); time.sleep(1.5)
            g.key("ctrl-t"); time.sleep(1.0); log.append("(unhide)")
        s = state(g); rounds += 1
        if not s: fails.append("shell stopped answering")
        else:
            if s["wins"]: fails.append("window did not close: %s" % s)
            if s["missed"] or s["rows"] or s["pix"]: fails.append("screen mismatch: %s" % s)
            if s["free"] < base["free"] - 8: fails.append("page frames leaked: %d -> %d" % (base["free"], s["free"]))
        if fails: g.png("build-text/d112_fail.png"); print("rounds:", log, "\n", g.screen()[-600:])
    end = state(g) if not fails else None
    print("[%s seed=%d %s] %d rounds, frames %s -> %s" % (vga, seed, mode, rounds, base["free"], end and end["free"]))
finally:
    g.close()
print("FAILED: %s" % fails if fails else "ALL PASS"); sys.exit(1 if fails else 0)
