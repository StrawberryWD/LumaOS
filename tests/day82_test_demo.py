"""tests/day82_test_demo.py - Day 82: the demo, from power-on to GUI + Terminal, run exactly as doc/demo.md describes it
    python3 tests/day82_test_demo.py   (needs ./build.sh)
  Boots lumaos-5.0.iso as a live CD (QEMU, std + vmware video) and walks the demo script:
   1 desktop (no window yet)            2 Terminal: ls / cat / hello / create / ls (files on RAM0)
   3 Files (Explorer)                   4 Text editor (textpad) takes keyboard input
   5 Info window                        6 Terminal still works after all windows are closed
  The screenshots land in doc/demo/NN-*.png (the ones doc/demo.md shows) when run with std video.
"""
import os, re, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from day43_helpers import Machine, read_sym, uw_count, uw_ids
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
def squash(s): return re.sub(r"\s+", "", s)
def has(s, *words): q = squash(s); return all(squash(w) in q for w in words)
def move_to(g, tx, ty):
    for _ in range(40):
        cx, cy = read_sym(g, "mouse_x"), read_sym(g, "mouse_y")
        dx, dy = tx - cx, ty - cy
        if abs(dx) <= 2 and abs(dy) <= 2: return True
        g.send("mouse_move %d %d" % (max(-60, min(60, dx)), max(-60, min(60, dy))), 0.05); time.sleep(0.12)
    return False
def click(g, x, y, wait=0.8):
    move_to(g, x, y)
    g.send("mouse_button 1", 0.25); time.sleep(0.25); g.send("mouse_button 0", 0.25); time.sleep(wait)
def wait_count(g, n, secs=8):
    t = time.time()
    while time.time() - t < secs:
        if uw_count(g) == n: return True
        time.sleep(0.4)
    return uw_count(g) == n

DOCK_TERM, DOCK_FILES, DOCK_TEXT, DOCK_INFO = (24, 55), (24, 95), (24, 140), (24, 185)
os.makedirs("doc/demo", exist_ok=True)
for vga in ("std", "vmware"):
    g = Machine(None, "d82" + vga, gui=True, elf="build/kernel.elf", vga=vga, cdrom="lumaos-5.0.iso", hd=False)
    t = "[%s] " % vga
    shot = lambda name: g.png("doc/demo/%s" % name if vga == "std" else "build-text/d82-%s-%s" % (vga, name))
    try:
        # 1 power-on -> desktop
        s = g.wait_for("Type 'help'", timeout=120); time.sleep(2)
        check(t + "1 boots to the desktop without any window", "Type 'help'" in s and uw_count(g) == 0)
        shot("01-desktop.png")
        # 2 Terminal (dock icon 1; the terminal window is a built-in window)
        click(g, *DOCK_TERM, wait=1.0)
        g.line("ls RAM0/Public/Doc", 1.5)
        check(t + "2 Terminal: ls shows welcome.txt", has(g.gui_screen(), "welcome.txt"), g.gui_screen()[-300:])
        g.line("hello", 2.0)
        check(t + "2 Terminal: a program runs by name (hello)", has(g.gui_screen(), "Hello from hello.sw"), g.gui_screen()[-300:])
        g.line("create RAM0/demo.txt", 1.5); g.line("ls RAM0", 1.5)
        check(t + "2 Terminal: create + ls on the writable RAM0 volume", has(g.gui_screen(), "demo.txt"), g.gui_screen()[-300:])
        shot("02-terminal.png")
        # 3 Files
        click(g, *DOCK_FILES, wait=1.0)
        check(t + "3 Files (Explorer) opens as a window", wait_count(g, 1))
        time.sleep(1.0); shot("03-files.png")
        # 4 Text editor takes input
        click(g, *DOCK_TEXT, wait=1.0)
        check(t + "4 Text editor opens next to Files (2 windows)", wait_count(g, 2))
        g.type("Hello LumaOS 5.0"); time.sleep(1.0)
        shot("04-text.png")
        # 5 Info
        click(g, *DOCK_INFO, wait=1.0)
        check(t + "5 Info opens (3 windows)", wait_count(g, 3))
        time.sleep(1.0); shot("05-info.png")
        # 6 close everything with Esc / [x]; Terminal still works
        g.key("esc"); time.sleep(1.5)
        check(t + "6 Esc closes Info (2 windows)", wait_count(g, 2))
        from day43_helpers import uw_top, uw_field
        for _ in range(2):                                                     # textpad (dirty -> asks, n discards), then Files
            w = uw_top(g)
            if w < 0: break
            x, y, ww = uw_field(g, w, "x"), uw_field(g, w, "y"), uw_field(g, w, "w")
            before = uw_count(g)
            click(g, x + ww - 11, y + 8, wait=1.5)
            if uw_count(g) == before:
                g.key("n"); time.sleep(1.5)
        check(t + "6 all windows closed with [x]", wait_count(g, 0), uw_count(g))
        click(g, *DOCK_TERM, wait=1.0)
        g.line("ls RAM0", 1.5)
        check(t + "6 Terminal still works; demo.txt is there", has(g.gui_screen(), "demo.txt"), g.gui_screen()[-300:])
    finally:
        g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
