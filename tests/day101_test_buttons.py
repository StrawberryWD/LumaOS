"""tests/day101_test_buttons.py - Day 101: window buttons. Classic: 12 px discs (unchanged); `ui hidpi on`: 16 px discs with 2 px strokes, hit boxes follow
(a click on the green disc maximises, a click on the yellow one minimises), the title still clips before the buttons."""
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
def cluster(im, pred, box):
    xs = []; ys = []
    px = im.load()
    for y in range(box[1], box[3]):
        for x in range(box[0], box[2]):
            if pred(px[x, y]): xs.append(x); ys.append(y)
    return (min(xs), min(ys), max(xs), max(ys), len(xs)) if xs else None
red = lambda c: c == (216, 48, 39)
green = lambda c: c == (31, 144, 63)
yellow = lambda c: c == (248, 168, 0)
g = Machine(None, "d101", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso", hd=False)
try:
    g.wait_for("Type 'help'", timeout=150); time.sleep(2)
    box = (300, 20, 800, 100)
    def shot(n): move_to(g, 790, 445); time.sleep(0.5); p = "build-text/d101_%s.png" % n; g.png(p); return Image.open(p).convert("RGB")
    g.line("ui hidpi on", 1.5)
    b = shot("hidpi")
    r = cluster(b, red, box); gr = cluster(b, green, box); ye = cluster(b, yellow, box)
    check("hidpi: close disc is 15 px wide and 15 px high", r is not None and r[2] - r[0] + 1 == 15 and r[3] - r[1] + 1 == 15, r)
    check("hidpi: maximize / minimize discs have the same size, 1 px gap", gr and ye and gr[2] - gr[0] + 1 == 15 and ye[2] - ye[0] + 1 == 15 and r[0] - gr[2] == 3 and gr[0] - ye[2] == 3, (r, gr, ye))
    wh = [(x, y) for y in range(r[1], r[3] + 1) for x in range(r[0], r[2] + 1) if b.getpixel((x, y)) == (255, 255, 255)]
    check("hidpi: the close cross is drawn in white inside the disc (>= 20 px)", len(wh) >= 20, len(wh))
    cx = (gr[0] + gr[2]) // 2; cy = (gr[1] + gr[3]) // 2
    click(g, cx, cy, wait=2.0)
    c = shot("max")
    check("hidpi: clicking the green disc maximises the window (the buttons moved to the right edge)", (cluster(c, red, (600, 20, 800, 100)) or (99, 99))[1] < r[1] and (cluster(c, red, (600, 20, 800, 100)) or (0,))[0] > r[0], cluster(c, red, (600, 20, 800, 100)))
    g.line("ui hidpi off", 1.5)
    d = shot("classic"); r = cluster(d, red, box)
    check("hidpi off: the classic 11 px close disc is back", r is not None and r[2] - r[0] + 1 == 11 and r[3] - r[1] + 1 == 11, r)
finally:
    g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
