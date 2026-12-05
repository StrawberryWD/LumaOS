"""tests/day85b_test_dockmin.py - Day 85b: Explorer / Textpad / About minimise INTO THE DOCK (like Terminal/Settings), and the Dock tooltip is always on top
    python3 tests/day85b_test_dockmin.py   (needs ./build.sh; GUI ISO, QEMU std)
  1  [-] button on Explorer: window hidden, NO small tab at the bottom of the desktop (pixels there equal the empty desktop), dock icon dimmed,
     running marker stays; clicking the dock icon restores it with focus. Same for Textpad and About.
  2  a window without a dock icon (Help) still gets the bottom tab when minimised (and the tab brings it back)
  3  the Dock tooltip is drawn above windows: with a maximised Explorer behind it the tooltip area differs from the same area without hover
"""
import os, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from PIL import Image
from day43_helpers import Machine, read_sym, read_int, uw_count, uw_ids, uw_field, uw_top
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
src = open("tests/day82_test_demo.py").read()
exec(src[src.index("def move_to"):src.index("DOCK_TERM, DOCK_FILES")])
DOCK_TERM, DOCK_FILES, DOCK_TEXT, DOCK_INFO = (24, 55), (24, 95), (24, 140), (24, 185)
BTN_W = 12   # WIN_BTN_W
def grab(g, name):
    path = "build-text/d85b-%s.png" % name
    g.png(path); return Image.open(path).convert("RGB")
def region(img, box): return list(img.crop(box).getdata())
def min_button(g, w):
    x, y, ww = uw_field(g, w, "x"), uw_field(g, w, "y"), uw_field(g, w, "w")
    return x + ww - 34, y + 8          # chrome_button_at: min button = [right-40, right-28)
def max_button(g, w):
    x, y, ww = uw_field(g, w, "x"), uw_field(g, w, "y"), uw_field(g, w, "w")
    return x + ww - 21, y + 8          # max button = [right-27, right-15)

g = Machine(None, "d85b", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso", hd=False)
try:
    g.wait_for("Type 'help'", timeout=120); time.sleep(2)
    base = grab(g, "empty")
    W, H = base.size
    tab_box = (60, H - 60, 300, H - 4)                        # where the bottom tabs would be (next to the left dock)
    for name, dock, title in (("Explorer", DOCK_FILES, "Explorer"), ("Textpad", DOCK_TEXT, "Textpad"), ("About", DOCK_INFO, "About")):
        click(g, *dock, wait=1.2)
        check("[%s] opens" % name, wait_count(g, 1))
        w = uw_ids(g)[0]
        bx, by = min_button(g, w)
        click(g, bx, by, wait=1.2)
        check("[%s] [-] minimises it" % name, uw_field(g, w, "min") == 1, (bx, by))
        shot = grab(g, name + "-min")
        same = region(shot, tab_box) == region(base, tab_box)
        check("[%s] no bottom tab: that desktop strip is unchanged" % name, same)
        click(g, *dock, wait=1.2)
        check("[%s] dock icon restores it with focus" % name, uw_field(g, w, "min") == 0 and uw_top(g) == w)
        click(g, *dock, wait=1.0); click(g, *dock, wait=1.0)   # minimise (toggle) and restore ...
        if uw_field(g, w, "min") == 1: click(g, *dock, wait=1.0)
        x, y, ww = uw_field(g, w, "x"), uw_field(g, w, "y"), uw_field(g, w, "w")
        click(g, x + ww - 11, y + 8, wait=1.5)                     # close
        if uw_count(g): g.key("n"); time.sleep(1.0)
        check("[%s] closed" % name, wait_count(g, 0))
    # 2 window without dock icon keeps its tab
    click(g, 24, 55, wait=1.0)
    g.line("help", 2.0)
    check("[Help] opens from the terminal", wait_count(g, 1))
    w = uw_ids(g)[0]; bx, by = min_button(g, w)
    click(g, bx, by, wait=1.2)
    shot = grab(g, "help-min")
    check("[Help] minimised -> a tab appears at the bottom (strip changed)", uw_field(g, w, "min") == 1 and region(shot, tab_box) != region(base, tab_box))
    click(g, 80, H - 14, wait=1.2)
    check("[Help] tab click brings it back", uw_field(g, w, "min") == 0)
    x, y, ww = uw_field(g, w, "x"), uw_field(g, w, "y"), uw_field(g, w, "w")
    click(g, x + ww - 11, y + 8, wait=1.5); wait_count(g, 0)
    # 3 tooltip on top of a maximised window
    click(g, *DOCK_FILES, wait=1.2); wait_count(g, 1)
    w = uw_ids(g)[0]; mx, my = max_button(g, w)
    click(g, mx, my, wait=1.2)
    check("[tooltip] Explorer maximised (covers the tooltip spot)", uw_field(g, w, "w") > 700, uw_field(g, w, "w"))
    g.send("mouse_move 0 -300", 0.3); move_to(g, 400, 400); time.sleep(0.6)
    nohover = grab(g, "tip-off")
    move_to(g, 24, 185); time.sleep(0.8)
    hover = grab(g, "tip-on")
    box = (52, 178, 120, 204)
    check("[tooltip] the tooltip is visible over the maximised window", region(hover, box) != region(nohover, box))
finally:
    g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
