"""tests/day77d_test_userwin.py - Day 77d: windows for user programs (SYS_WIN_OPEN/CLOSE/DRAW/EVENT)
    python3 tests/day77d_test_userwin.py   (needs ./build.sh and LUMAOS_TEXT=1 ./build.sh)
  * build: winhello.sw builds without warnings; syscall numbers agree between library and kernel
  * text mode: opening a window fails with ENODEV (a clean message, exit code 1)
  * GUI (std + vmware): the window opens and is painted from the user program's drawing ops,
    keyboard / mouse click / title-bar drag / [x] close are delivered as events (checked through the program's
    log file), the frame pool is the same before and after (canvas frames are returned),
    and the kernel boots from the HD with the new layout (bss < 0x300000, entry at 0x10000)
"""
import shutil, subprocess, sys, os, re, time
sys.path.insert(0, os.path.dirname(__file__))
from day43_helpers import Machine, nm_symbol
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
def squash(s): return re.sub(r"\s+", "", s)
def has(s, *words): q = squash(s); return all(squash(w) in q for w in words)

p = subprocess.run(["tools/build_user.sh", "user-out"], capture_output=True, text=True)
check("build_user.sh succeeds, no warnings", p.returncode == 0 and "warning" not in p.stderr, p.stderr[-800:])
check("winhello.sw built", os.path.exists("user-out/winhello.sw"))
ul = open("user/include/luma.h").read(); ks = open("kernel/syscall/syscall.h").read()
for n, v in (("SYS_WIN_OPEN", "29"), ("SYS_WIN_CLOSE", "30"), ("SYS_WIN_DRAW", "31"), ("SYS_WIN_EVENT", "32")):
    u = re.search(r"#define\s+%s\s+(\d+)" % n, ul); k = re.search(r"#define\s+%s\s+(\d+)" % n, ks)
    check("%s = %s in library and kernel" % (n, v), u and k and u.group(1) == k.group(1) == v)
end = int(subprocess.run("nm build/kernel.elf | grep ' _end'", shell=True, capture_output=True, text=True).stdout.split()[0], 16)
check("kernel .bss ends below the 0x300000 GUI back buffer (_end=%#x)" % end, end < 0x300000)
first = subprocess.run("nm -n build/kernel.elf | grep -m1 -E ' [Tt] '", shell=True, capture_output=True, text=True).stdout.split()
check("first kernel function is _start at 0x10000 (the loader jumps there)", first[0] == "00010000" and first[2] == "_start", first)

# ---- text mode: ENODEV
shutil.copyfile("lumaos-5.0-text.img", "build-text/test-d77d.img")
m = Machine("build-text/test-d77d.img", "d77d", gui=False)
try:
    m.wait_for("Text-mode shell ready", timeout=90)
    m.line("cd IDE3", 1.0)
    m.line("clear", 0.5); m.line("run winhello.sw", 4.0)
    s = m.text_screen()
    check("text mode: winhello fails cleanly (ENODEV, exit code 1)", has(s, "cannot open a window", "exited with code 1"), s[-400:])
finally:
    m.close()

def free_frames(g):
    s = g.gui_screen()
    return s

def rd(g, sym):
    return int.from_bytes(g._read_bytes(nm_symbol("build/kernel.elf", sym), 4), "little", signed=True)

def move_to(g, tx, ty):
    """Relative mouse motion until the pointer (mouse_x/mouse_y) is at tx,ty (+-2)."""
    for _ in range(40):
        cx, cy = rd(g, "mouse_x"), rd(g, "mouse_y")
        dx, dy = tx - cx, ty - cy
        if abs(dx) <= 2 and abs(dy) <= 2: return True
        dx = max(-60, min(60, dx)); dy = max(-60, min(60, dy))
        g.send("mouse_move %d %d" % (dx, dy), 0.05); time.sleep(0.12)
    return False

def click(g, x, y):
    ok = move_to(g, x, y)
    g.send("mouse_button 1", 0.2); time.sleep(0.2); g.send("mouse_button 0", 0.2); time.sleep(0.5)
    return ok

for vga in ("std", "vmware"):
    shutil.copyfile("lumaos-5.0.img", "build-text/test-d77dg%s.img" % vga)
    g = Machine("build-text/test-d77dg%s.img" % vga, "d77dg" + vga, gui=True, elf="build/kernel.elf", vga=vga)
    t = "[%s] " % vga
    try:
        g.wait_for("Type 'help'", timeout=120); time.sleep(2)
        g.line("cd IDE3", 1.0)
        g.line("clear", 0.5); g.line("pginfo", 1.5)
        before = squash(g.gui_screen())
        g.line("run winhello.sw IDE3/w77d.log", 4.0)
        mx, my, mw, mh = (rd(g, "modal_" + k) for k in "xywh")
        check(t + "window opened (%d,%d %dx%d)" % (mx, my, mw, mh), mw > 300 and mh > 200)
        # painted: the client area holds several distinct colours (body, text, three bars, rule)
        sw = rd(g, "g_screen_w")
        rows = [g._read_bytes(0x300000 + (my + 20 + y) * sw + mx + 2, 320) for y in range(0, 190, 3)]
        colors = set(b for r in rows for b in r)
        check(t + "client area painted from the program's drawing ops (%d colours)" % len(colors), len(colors) >= 5)
        # keyboard
        g.key("a"); g.key("b"); time.sleep(0.5)
        # click inside the client area
        ok = click(g, mx + 100, my + 100)
        check(t + "pointer reached the client area", ok)
        # drag the title bar 40 px to the left
        move_to(g, mx + 60, my + 8)
        g.send("mouse_button 1", 0.2); time.sleep(0.2)
        for _ in range(4): g.send("mouse_move -10 0", 0.05); time.sleep(0.15)
        g.send("mouse_button 0", 0.2); time.sleep(0.5)
        nx = rd(g, "modal_x")
        check(t + "title-bar drag moves the window (%d -> %d)" % (mx, nx), nx < mx - 20)
        # close through [x]: top-right of the (moved) window
        click(g, nx + mw - 11, my + 8)
        time.sleep(1.0)
        g.line("clear", 0.5); g.line("run cat.sw IDE3/w77d.log", 3.0)
        s = g.gui_screen()
        check(t + "log: open event with the client size", has(s, "open 320 200"), s[-500:])
        check(t + "log: key events", s.count("key ") >= 2, s[-500:])
        check(t + "log: mouse down and up with client-relative coordinates", re.search(r"down \d+ \d+ 1", s) and re.search(r"up \d+ \d+ \d", s), s[-500:])
        m2 = re.search(r"down (\d+) (\d+) 1", s)
        check(t + "log: down position is inside the client area (~98,81)", m2 and 60 <= int(m2.group(1)) <= 140 and 50 <= int(m2.group(2)) <= 120, s[-500:])
        check(t + "log: click count (d field) is 1 for an isolated click", has(s, "clicks 1"), s[-500:])
        check(t + "log: close event", has(s, "close"), s[-500:])
        g.line("clear", 0.5); g.line("pginfo", 1.5)
        after = squash(g.gui_screen())
        fb = re.search(r"(\d+)of(\d+)framesfree", before); fa = re.search(r"(\d+)of(\d+)framesfree", after)
        check(t + "frame pool unchanged after the window closed (%s -> %s)" % (fb and fb.group(1), fa and fa.group(1)), fb and fa and fb.group(0) == fa.group(0), after[-300:])
        # a second run works (canvas re-allocated, nothing stuck)
        g.line("run winhello.sw", 3.0)
        check(t + "second open works", rd(g, "modal_w") > 300)
        g.png("build-text/d77d-%s.png" % vga)
    finally:
        g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
