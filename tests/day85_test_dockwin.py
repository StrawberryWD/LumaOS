"""tests/day85_test_dockwin.py - Day 85: Dock toggle + one z-order for built-in and user windows
    python3 tests/day85_test_dockwin.py   (needs ./build.sh; GUI ISO, QEMU std + vmware)
  1  Dock "Files" with no Explorer -> starts one; clicking again while it is in front -> minimises it; again -> restores + focus;
     never more than one Explorer however often it is clicked (Text / Info the same)
  2  Terminal (built-in) and Explorer (user window) share ONE stacking order: whoever was raised last is on top, keyboard focus follows
     (active_window = built-in focus, uw top = user focus; exactly one of them owns the keyboard)
  3  closing the front user window hands focus to the next-front window, built-in or user
  4  stress: 80 random Dock / close / minimise actions never crash the VM, windows <= 6, stacking stamps stay consistent
"""
import os, random, re, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from day43_helpers import Machine, read_int, read_sym, uw_count, uw_ids, uw_field, uw_top
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
src = open("tests/day82_test_demo.py").read()
exec(src[src.index("def move_to"):src.index("DOCK_TERM, DOCK_FILES")])      # move_to / click / wait_count (same mouse helpers as the demo)
DOCK_TERM, DOCK_FILES, DOCK_TEXT, DOCK_INFO = (24, 55), (24, 95), (24, 140), (24, 185)
def titles(g): return [uw_field(g, w, "min") for w in uw_ids(g)]
def stamp_uw(g, w): return read_int(g, "uw_zs", 4 * w)
def stamp_b(g, w): return read_int(g, "win_zs", 4 * w)
def focus_owner(g):
    """'builtin' / 'user' / 'none' - who owns the keyboard"""
    act = read_sym(g, "active_window"); act = act - (1 << 32) if act >= 1 << 31 else act
    u = uw_top(g)
    return "builtin" if act >= 0 else ("user" if u >= 0 else "none")

for vga in ("std", "vmware"):
    g = Machine(None, "d85" + vga, gui=True, elf="build/kernel.elf", vga=vga, cdrom="lumaos-5.0.iso", hd=False)
    t = "[%s] " % vga
    try:
        g.wait_for("Type 'help'", timeout=120); time.sleep(2)
        # 1 toggle
        click(g, *DOCK_FILES, wait=1.2)
        check(t + "1 Files starts one Explorer", wait_count(g, 1))
        e = uw_ids(g)[0]
        click(g, *DOCK_FILES, wait=1.2)
        check(t + "1 second click (in front) minimises it, no second Explorer", uw_count(g) == 1 and uw_field(g, e, "min") == 1, uw_count(g))
        click(g, *DOCK_FILES, wait=1.2)
        check(t + "1 third click restores it with focus", uw_count(g) == 1 and uw_field(g, e, "min") == 0 and focus_owner(g) == "user")
        for _ in range(3): click(g, *DOCK_FILES, wait=0.8)
        check(t + "1 many clicks never give more than one Explorer", uw_count(g) == 1, uw_count(g))
        if uw_field(g, e, "min") == 1: click(g, *DOCK_FILES, wait=1.0)         # make sure it is up again
        # 2 shared stacking order with the built-in Terminal
        click(g, *DOCK_TERM, wait=1.2)
        check(t + "2 Terminal click: built-in focus, stamp above Explorer", focus_owner(g) == "builtin" and stamp_b(g, 0) > stamp_uw(g, e),
              (focus_owner(g), stamp_b(g, 0), stamp_uw(g, e)))
        click(g, *DOCK_FILES, wait=1.2)
        if uw_field(g, e, "min") == 1: click(g, *DOCK_FILES, wait=1.2)
        check(t + "2 Files click: Explorer above Terminal, user focus", focus_owner(g) == "user" and stamp_uw(g, e) > stamp_b(g, 0),
              (focus_owner(g), stamp_b(g, 0), stamp_uw(g, e)))
        g.line("echo", 0.5)                                                      # a key goes to Explorer, not to the Terminal
        click(g, *DOCK_TERM, wait=1.2)
        g.line("ls RAM0", 1.5)
        check(t + "2 keyboard follows focus: Terminal runs ls again", "System" in g.gui_screen().replace(" ", "") or "System/" in g.gui_screen(), g.gui_screen()[-200:])
        # 3 closing hands focus on
        click(g, *DOCK_FILES, wait=1.2)
        if uw_field(g, e, "min") == 1: click(g, *DOCK_FILES, wait=1.2)
        x, y, w = uw_field(g, e, "x"), uw_field(g, e, "y"), uw_field(g, e, "w")
        click(g, x + w - 11, y + 8, wait=1.5)
        check(t + "3 closing Explorer: no user windows, focus back on the Terminal", wait_count(g, 0) and focus_owner(g) == "builtin", focus_owner(g))
        # 4 stress
        rnd = random.Random(85)
        ok = True
        for i in range(80):
            a = rnd.choice(["files", "files", "text", "info", "term", "close", "min"])
            if a == "files": click(g, *DOCK_FILES, wait=0.5)
            elif a == "text": click(g, *DOCK_TEXT, wait=0.5)
            elif a == "info": click(g, *DOCK_INFO, wait=0.5)
            elif a == "term": click(g, *DOCK_TERM, wait=0.5)
            else:
                w = uw_top(g)
                if w >= 0:
                    x, y, ww = uw_field(g, w, "x"), uw_field(g, w, "y"), uw_field(g, w, "w")
                    click(g, x + ww - (11 if a == "close" else 55), y + 8, wait=0.8)
                    if a == "close" and uw_count(g) and w in uw_ids(g): g.key("n"); time.sleep(0.5)
            if uw_count(g) > 6: ok = False
        time.sleep(1.5)
        st = g.send("info status", 0.5) if hasattr(g, "send") else ""
        check(t + "4 stress: VM still running, <= 6 windows", ok and "running" in str(st), st)
        # stamps: the user-window order (uw_ids bottom -> top) must have increasing stamps
        st_list = [stamp_uw(g, w) for w in uw_ids(g)]
        check(t + "4 stress: stamps increase from bottom to top", st_list == sorted(st_list), st_list)
    finally:
        g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
