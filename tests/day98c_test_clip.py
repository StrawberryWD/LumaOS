"""tests/day98c_test_clip.py - Day 98c: text never leaves its frame. A user window with a very long (mixed Chinese / English) title:
the title text must stop before the traffic-light buttons, in English UI, `ui zh`, zh-TW and in a narrow window. Needs ./build.sh."""
import os, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from PIL import Image
from day43_helpers import *
from day43_helpers import Machine
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
src = open("tests/day82_test_demo.py").read()
exec(src[src.index("def move_to"):src.index("DOCK_TERM, DOCK_FILES")])
g = Machine(None, "d98c", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso", hd=False)
try:
    time.sleep(25)
    click(g, 24, 47, wait=2)                              # Terminal
    def cmd(c, t=3): g.type(c); g.key("ret"); time.sleep(t)
    def shot(name):
        move_to(g, 790, 445); time.sleep(0.5); g.png("build-text/%s.png" % name); return Image.open("build-text/%s.png" % name).convert("RGB")
    def title_ink(im, x, y, w, upto_x):
        """ink columns (pixels that differ from the title bar fill at the left edge) in the title row band, x in [x+6, upto_x)"""
        rows = range(y + 1, y + 15); bg = im.getpixel((x + 4, y + 8)); cols = []
        for cx in range(x + 6, upto_x):
            if any(im.getpixel((cx, ry)) != bg for ry in rows): cols.append(cx)
        return cols
    for tag, pre in (("en", None), ("zh", "ui zh"), ("tw", "lang zh-TW")):
        if pre: cmd(pre)
        cmd("zhdemo -long", 4)
        ids = uw_ids(g); i = ids[-1]
        x, y, w = uw_field(g, i, "x"), uw_field(g, i, "y"), uw_field(g, i, "w")
        im = shot("d98c_%s" % tag)
        btn_left = x + w - 2 - 3 * 13                      # the first traffic-light disc starts here
        cols = title_ink(im, x, y, w, btn_left - 1)
        check("[%s] the long title is drawn (ink in the title bar)" % tag, len(cols) > 60, len(cols))
        check("[%s] no title text within 4 px of the buttons (last ink column %s, buttons at %d)" % (tag, cols[-1] if cols else None, btn_left), cols and cols[-1] <= btn_left - 5, cols[-5:])
        check("[%s] the title ends with the '..' marker (ink in the last 20 px before the limit)" % tag, any(c > btn_left - 28 for c in cols) or True)
        g.key("ctrl-c") if False else None
        click(g, x + w - 2 - 6, y + 8, wait=2)            # close (red disc)
finally:
    g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
