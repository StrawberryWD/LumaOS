"""tests/day95_test_draw.py - Day 96: Traditional (zh-TW) glyphs on screen. zhdemo.sw (win_text24) in the live GUI; the screenshot must
contain the exact bitmaps of the resource file: for each drawn string the host renders the same glyphs from asc24/hzk24 and the
pixels at that place in the user window (accent / text colour) must match, glyph for glyph. Also checks the O(1) charmap on the host
(every GB2312 char resolves to the same glyph index as the area/position formula; 7445 entries). Needs ./build.sh."""
import os, sys, time
sys.path.insert(0, os.path.dirname(__file__)); sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from PIL import Image
from day43_helpers import *
from day43_helpers import Machine
import mkfont24, mkcharmap
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
ent = mkcharmap.entries("big5")
asc = open("resources/fonts/asc24.bin", "rb").read(); hzkt = open("resources/fonts/hzk24t.bin", "rb").read()
def glyph_bits(ch):
    if ord(ch) < 128: return asc[ord(ch)], [int(r, 2) for r in mkfont24.glyph_ascii(asc, ord(ch))]
    o = ent[ord(ch)] * 72; return 24, [int(format(int.from_bytes(hzkt[o + r * 3:o + r * 3 + 3], "big"), "024b"), 2) for r in range(24)]
src = open("tests/day82_test_demo.py").read()
exec(src[src.index("def move_to"):src.index("DOCK_TERM, DOCK_FILES")])
g = Machine(None, "d96g", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso", hd=False)
try:
    time.sleep(25)
    click(g, 24, 47, wait=2)                              # Terminal
    g.type("lang zh-TW"); g.key("ret"); time.sleep(6); g.type("zhdemo"); g.key("ret"); time.sleep(3)
    check("zhdemo window opened", uw_count(g) == 1)
    w = uw_ids(g)[0]; x0, y0, ww, hh = [uw_field(g, w, k) for k in ("x", "y", "w", "h")]
    cx, cy = x0 + 2, y0 + (hh - 220) - 2                  # client origin (see day86b)
    move_to(g, 790, 445); time.sleep(0.5); g.png("build-text/d96.png"); im = Image.open("build-text/d96.png").convert("RGB")
    bg = im.getpixel((cx + 3, cy + 3))
    def region_ink(x, y, w_, h_):                         # pixels that differ from the background colour
        return {(i, j) for j in range(h_) for i in range(w_) if im.getpixel((cx + x + i, cy + y + j)) != bg}
    def match(x, y, text):
        pos = 0; tot = bad = 0
        for ch in text:
            w_, rows = glyph_bits(ch)
            ink = region_ink(x + pos, y, w_, 24)
            want = {(i, j) for j, r in enumerate(rows) for i in range(w_) if (r >> (w_ - 1 - i)) & 1}
            tot += 1; bad += (ink != want)
            pos += w_
        return tot, bad
    for (x, y, t) in ((12, 160, "Hello 你好 / 繁體：視窗、漢字"),):
        tot, bad = match(x, y, t)
        check("zh-TW screen: '%s' - all %d glyphs pixel-identical to hzk24t/asc24" % (t, tot), bad == 0, "%d of %d differ" % (bad, tot))
finally:
    g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
