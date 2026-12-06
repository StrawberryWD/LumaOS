"""tests/day91b_test_maximize.py - Day 91b: a user window (About/Info with a scrollbar) fills the whole window after maximize
(it used to stay in the top-left corner: canvas size was fixed at win_open). Live ISO, GUI build."""
import os, sys, time
sys.path.insert(0, os.path.dirname(__file__)); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from PIL import Image
from day43_helpers import *
from day43_helpers import Machine
src = open("tests/day82_test_demo.py").read()
exec(src[src.index("def move_to"):src.index("DOCK_TERM, DOCK_FILES")])
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
def shot(g, n):
    move_to(g, 790, 445); time.sleep(0.5); p = "build-text/d91b-%s.png" % n; g.png(p); return Image.open(p).convert("RGB")
def dark(im, box):     # count text-coloured (dark) pixels in a box
    return sum(1 for q in im.crop(box).getdata() if sum(q) < 200)
g = Machine(None, "d91b", gui=True, elf="build/kernel.elf", vga="vmware", cdrom="lumaos-5.0.iso", hd=False)
try:
    g.wait_for("Type 'help'", timeout=120) if False else time.sleep(25)
    click(g, 24, 95, wait=3)                            # dock: Explorer (list + selection bar + status line, fixed 520x300 at open)
    a = shot(g, "normal")
    HI = (26, 115, 232)
    def hi_right(im, y=110):                                   # right-most x of the blue selection bar on row y=110
        xs = [x for x in range(0, 800) if sum(abs(u - v) for u, v in zip(im.getpixel((x, y)), HI)) < 40]
        return max(xs) if xs else -1
    def status_y(im):                                   # lowest y with dark text in the left column (status line)
        ys = [y for y in range(60, 450) if any(sum(im.getpixel((x, y))) < 200 for x in range(52, 120))]
        return max(ys) if ys else -1
    check("normal size: selection bar ends near x=655", 640 <= hi_right(a) <= 660, hi_right(a))
    click(g, 640, 57, wait=2.0)                         # maximize button
    b = shot(g, "max")
    check("maximized: selection bar re-laid out to the new width (reaches x>=780)", hi_right(b, 81) >= 780, hi_right(b, 81))
    check("maximized: status line moved down with the window (y > 400)", status_y(b) > 400, status_y(b))
    click(g, 780, 12, wait=0.1) if False else None
finally:
    g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
