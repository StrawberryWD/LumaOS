"""tests/day78a_test_multiwin.py - Day 78a: several user windows at the same time
    python3 tests/day78a_test_multiwin.py   (needs ./build.sh)
  GUI (std + vmware): Explorer from the dock, then About (Info) from the dock while Explorer stays open (2 windows);
  clicking the lower window raises it and gives it the keyboard (Esc goes to the focused window only);
  double-click a text file in Explorer -> textpad opens as a third window and Explorer stays alive (clicks still work);
  every window can be closed with [x]; the frame pool is the same at the end (canvases freed); the terminal still works.
"""
import shutil, sys, os, re, time
sys.path.insert(0, os.path.dirname(__file__))
from day43_helpers import Machine, read_sym, uw_count, uw_ids, uw_field, uw_top
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
def squash(s): return re.sub(r"\s+", "", s)
def has(s, *words): q = squash(s); return all(squash(w) in q for w in words)
def rd(g, sym): return read_sym(g, sym)
def move_to(g, tx, ty):
    for _ in range(40):
        cx, cy = rd(g, "mouse_x"), rd(g, "mouse_y")
        dx, dy = tx - cx, ty - cy
        if abs(dx) <= 2 and abs(dy) <= 2: return True
        g.send("mouse_move %d %d" % (max(-60, min(60, dx)), max(-60, min(60, dy))), 0.05); time.sleep(0.12)
    return False
def click(g, x, y, wait=0.8):
    move_to(g, x, y)
    g.send("mouse_button 1", 0.25); time.sleep(0.25); g.send("mouse_button 0", 0.25); time.sleep(wait)
def dclick(g, x, y):
    move_to(g, x, y)
    for _ in range(2):
        g.send("mouse_button 1", 0.1); time.sleep(0.12); g.send("mouse_button 0", 0.1); time.sleep(0.12)
    time.sleep(1.0)
def wait_count(g, n, secs=8):
    t = time.time()
    while time.time() - t < secs:
        if uw_count(g) == n: return True
        time.sleep(0.4)
    return uw_count(g) == n
def geom(g, wid): return tuple(uw_field(g, wid, k) for k in "xywh")

for vga in ("std", "vmware"):
    shutil.copyfile("lumaos-5.0.img", "build-text/test-d78am%s.img" % vga)
    g = Machine("build-text/test-d78am%s.img" % vga, "d78am" + vga, gui=True, elf="build/kernel.elf", vga=vga)
    t = "[%s] " % vga
    try:
        g.wait_for("Type 'help'", timeout=120); time.sleep(2)
        g.line("pginfo", 1.5)
        free0 = re.search(r"(\d+)of\d+framesfree", squash(g.gui_screen()))
        click(g, 24, 95)                                                       # dock: Files
        check(t + "Files (explorer) opened: 1 window", wait_count(g, 1))
        click(g, 24, 185)                                                      # dock: Info
        check(t + "Info opened while Explorer is open: 2 windows", wait_count(g, 2))
        ids = uw_ids(g)
        check(t + "Info is on top (it has the keyboard focus)", len(ids) == 2 and uw_top(g) == ids[1])
        ex, info = ids[0], ids[1]
        # raise Explorer: click on its visible title bar (left part, above Info's top edge or left of it)
        gx, gy, gw, gh = geom(g, ex)
        ix, iy, iw, ih = geom(g, info)
        px = gx + 20; py = gy + 8                                              # left part of Explorer's title bar
        if px >= ix and gy + 8 >= iy: px = gx + 20                             # (the cascade keeps this part visible)
        click(g, px, py)
        check(t + "clicking the lower window raises it (focus moves)", uw_top(g) == ex, (uw_ids(g), uw_top(g)))
        g.key("esc"); time.sleep(1.0)
        check(t + "Esc goes to the focused window only (Explorer ignores it, About stays)", uw_count(g) == 2)
        # raise About by clicking its title, Esc closes it
        ix, iy, iw, ih = geom(g, info)
        gx, gy, gw, gh = geom(g, ex)
        by = iy + ih - 12                                                      # About's bottom edge sticks out below Explorer
        assert by >= gy + gh, (by, gy + gh)
        click(g, ix + 60, by)
        check(t + "About raised again", uw_top(g) == info)
        g.key("esc"); time.sleep(1.5)
        check(t + "Esc closed About; Explorer is still there", wait_count(g, 1) and uw_ids(g) == [ex])
        # Explorer: select a text file and double-click -> textpad as a second window, Explorer alive
        gx, gy, gw, gh = geom(g, ex)
        g.line("create e78.txt", 1.0) if False else None
        row = lambda i: (gx + 2 + 60, gy + 19 + 40 + 12 * i + 5)
        # find the first *.txt row by trying rows until textpad opens
        opened = False
        for _ in range(4):                                                      # row 2 = first file (rows 0-1 are the directories Public/ System/)
            dclick(g, *row(2))
            if wait_count(g, 2, 5): opened = True; break
        check(t + "double-click opened a program window next to Explorer (2 windows)", opened)
        if opened:
            ids = uw_ids(g)
            tw = geom(g, ids[1])[2]
            check(t + "the new window is textpad (width 604)" , tw == 604, tw)
            g.type("hi"); time.sleep(0.8)
            # Explorer is not frozen: click it (raise) and check focus moves
            gx, gy, gw, gh = geom(g, ex)
            click(g, gx + 20, gy + 8)
            check(t + "Explorer still responds while textpad is open", uw_top(g) == ex)
            # close textpad with [x] (it has unsaved changes -> asks; n discards)
            tx, ty, tw_, th = geom(g, ids[1])
            click(g, tx + tw_ - 11, ty + 8, wait=1.5)
            g.key("n"); time.sleep(2.0)
            check(t + "textpad closed (asked, n discarded): back to 1 window", wait_count(g, 1, 8), uw_count(g))
        # close Explorer with [x]
        if uw_count(g) >= 1:
            ex_id = uw_ids(g)[0]
            gx, gy, gw, gh = geom(g, ex_id)
            click(g, gx + gw - 11, gy + 8, wait=1.5)
        check(t + "all windows closed", wait_count(g, 0, 8), uw_count(g))
        time.sleep(1.0)
        g.line("clear", 0.5); g.line("pginfo", 1.5)
        free1 = re.search(r"(\d+)of\d+framesfree", squash(g.gui_screen()))
        check(t + "frame pool back to the start value (%s -> %s)" % (free0 and free0.group(1), free1 and free1.group(1)),
              free0 and free1 and free0.group(1) == free1.group(1), g.gui_screen()[-300:])
        g.line("version", 4.0)
        check(t + "terminal still works: version window opens", uw_count(g) == 1)
        g.key("esc"); time.sleep(1.0)
        g.png("build-text/d78a-%s.png" % vga)
    finally:
        g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
