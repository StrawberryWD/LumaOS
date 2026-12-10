"""tests/day95_test_draw.py - Day 95: arbitrary glyphs on screen. zhdemo.sw (win_text24) in the live GUI; the screenshot must
contain the exact bitmaps of the resource file: for each drawn string the host renders the same glyphs from asc24/hzk24 and the
pixels at that place in the user window (accent / text colour) must match, glyph for glyph. Also checks the O(1) charmap on the host
(every GB2312 char resolves to the same glyph index as the area/position formula; 7445 entries). Needs ./build.sh."""
import os, sys, time
sys.path.insert(0, os.path.dirname(__file__)); sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from PIL import Image
from day43_helpers import *
from day43_helpers import Machine
import mkfont24
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
# --- host: the generated page table equals the formula ---
import re
src = open("kernel/lib/charmap_gb2312.c").read()
page = [int(v) for v in re.search(r"page\[256\] = \{(.*?)\};", src, re.S).group(1).replace("\n", "").split(",") if v.strip()]
data = [int(v) for v in re.search(r"data\[\d+\] = \{(.*?)\};", src, re.S).group(1).replace("\n", "").split(",") if v.strip()]
ok = n = 0
for qu in range(1, 95):
    for wei in range(1, 95):
        try: ch = bytes([0xA0 + qu, 0xA0 + wei]).decode("gb2312")
        except UnicodeDecodeError: continue
        if len(ch) != 1 or ord(ch) < 0x80: continue
        n += 1; ok += data[page[ord(ch) >> 8] * 256 + (ord(ch) & 255)] == (qu - 1) * 94 + wei
check("O(1) charmap = area/position formula for all %d GB2312 characters" % n, n == 7445 and ok == n, (n, ok))
check("unlisted code point maps to 0 (no glyph)", data[page[0x9FA5 >> 8] * 256 + (0x9FA5 & 255)] == 0)
# --- screen ---
asc = open("resources/fonts/asc24.bin", "rb").read(); hzk = open("resources/fonts/hzk24.bin", "rb").read()
def glyph_bits(ch):
    if ord(ch) < 128: return asc[ord(ch)], [int(r, 2) for r in mkfont24.glyph_ascii(asc, ord(ch))]
    b = ch.encode("gb2312"); return 24, [int(r, 2) for r in mkfont24.glyph_hz(hzk, b[0], b[1])]
src = open("tests/day82_test_demo.py").read()
exec(src[src.index("def move_to"):src.index("DOCK_TERM, DOCK_FILES")])
g = Machine(None, "d95", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso", hd=False)
try:
    time.sleep(25)
    click(g, 24, 47, wait=2)                              # Terminal
    g.type("zhdemo"); g.key("ret"); time.sleep(3)
    check("zhdemo window opened", uw_count(g) == 1)
    w = uw_ids(g)[0]; x0, y0, ww, hh = [uw_field(g, w, k) for k in ("x", "y", "w", "h")]
    cx, cy = x0 + 2, y0 + (hh - 220) - 2                  # client origin (see day86b)
    move_to(g, 790, 445); time.sleep(0.5); g.png("build-text/d95.png"); im = Image.open("build-text/d95.png").convert("RGB")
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
    for (x, y, t) in ((12, 10, "你好，LumaOS！"), (12, 40, "中文桌面、汉字显示"), (12, 70, "ABC abc 0123 中英文混排"), (12, 100, "窗口、菜单、终端都将支持")):
        tot, bad = match(x, y, t)
        check("screen: '%s' - all %d glyphs pixel-identical to the font file" % (t, tot), bad == 0, "%d of %d glyphs differ" % (bad, tot))
    # missing glyph: "缺字示例：" is 5 full-width characters = 120 px, then U+9FA5 = a hollow 24 px box, then a normal 'X'
    t, bad = match(12, 130, "缺字示例：")
    check("screen: '缺字示例：' glyphs identical", bad == 0)
    box = region_ink(12 + 120, 130, 24, 24)
    check("screen: missing glyph U+9FA5 = hollow box (frame pixels, empty inside)", (4, 3) in box and (20, 20) in box and (12, 12) not in box and len(box) > 50, len(box))
    t, bad = match(12 + 120 + 24, 130, "X")
    check("screen: 'X' after the box is pixel-identical", bad == 0)
finally:
    g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
