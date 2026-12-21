"""tests/day99_test_ui14.py - Day 99: the crisp 14 px UI font (tools/mkfont14.py: hinted FreeType bitmaps in 16x16 cells) in the GUI chrome.
GUI: menu bar, Help popup (English / zh-CN / zh-TW), HiDPI bars: the screenshot must equal a host rendering of the font files glyph for glyph;
`ui hidpi off` brings back the classic bar pixel for pixel. Text: glyph cache benchmark (DAY98). Needs ./build.sh and LUMAOS_TEXT=1 ./build.sh."""
import os, sys, time, re
sys.path.insert(0, os.path.dirname(__file__)); sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from PIL import Image
from day43_helpers import *
from day43_helpers import Machine
import mkcharmap
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
asc = open("resources/fonts/asc14.bin", "rb").read(); hz = open("resources/fonts/hzk14.bin", "rb").read(); hzt = open("resources/fonts/hzk14t.bin", "rb").read()
ent = mkcharmap.entries("big5")
check("font file sizes (asc14 8448, hzk14 282752, hzk14t 438592)", (len(asc), len(hz), len(hzt)) == (8448, 282752, 438592))
def cell(b): return {(x, y) for y in range(16) for x in range(16) if (int.from_bytes(b[y * 2:y * 2 + 2], "big") >> (15 - x)) & 1}
def glyph(ch, tw):
    cp = ord(ch)
    if 32 <= cp < 127: return asc[cp], cell(asc[256 + cp * 32:256 + cp * 32 + 32])
    def cn():
        try: b = ch.encode("gb2312")
        except UnicodeEncodeError: return None
        o = ((b[0] - 0xA1) * 94 + (b[1] - 0xA1)) * 32; return hz[o:o + 32]
    def tc():
        return hzt[ent[cp] * 32:ent[cp] * 32 + 32] if cp in ent else None
    for f in ((tc, cn) if tw else (cn, tc)):
        d = f()
        if d: return 15, cell(d)
    raise KeyError(ch)
def text_ink(text, tw, bold=False):
    x = 0; ink = set()
    for ch in text:
        w, g = glyph(ch, tw); ink |= {(x + i, j) for i, j in g}
        if bold: ink |= {(x + i + 1, j) for i, j in g}
        x += w
    return x, ink
def width(text, tw): return text_ink(text, tw)[0]

src = open("tests/day82_test_demo.py").read()
exec(src[src.index("def move_to"):src.index("DOCK_TERM, DOCK_FILES")])
g = Machine(None, "d99", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso", hd=False)
try:
    time.sleep(25)
    click(g, 24, 47, wait=2)                              # Terminal
    def shot(name):
        move_to(g, 790, 445); time.sleep(0.5); g.png("build-text/%s.png" % name); return Image.open("build-text/%s.png" % name).convert("RGB")
    def region_matches(im, x, y, text, tw, bold=False):
        w, want = text_ink(text, tw, bold); bg = im.getpixel((x - 1, y)); got = set()
        for j in range(16):
            for i in range(w + 2):
                if im.getpixel((x + i, y + j)) != bg: got.add((i, j))
        want = {(i, j) for i, j in want}
        return got == want, len(got), len(want)
    def cmd(c, t=3): g.type(c); g.key("ret"); time.sleep(t)
    def chrome(tag, mb, item_h, item_dy, langs):
        """menu bar 'app name' (bold) + Help + the Help popup items, for each language setting"""
        for (tw, label, app, help_, items) in langs:
            if label == "en":
                app, help_, items = "Terminal", "Help", ("Help", "Version")
            lw = width("LumaOS", tw); ax = 26 + lw + 4 + 6; hx = ax + width(app, tw) + 14
            im = shot("d99_%s_%s" % (tag, label))
            ok, got, want = region_matches(im, ax + 7, (mb - 8) // 2 - 4, app, tw, bold=True)
            check("[%s %s] menu bar app name '%s' (bold) pixel-identical to the 14 px font" % (tag, label, app), ok, (got, want))
            ok, got, want = region_matches(im, hx + 7, (mb - 8) // 2 - 4, help_, tw)
            check("[%s %s] menu bar '%s' pixel-identical" % (tag, label, help_), ok, (got, want))
            click(g, hx + 5, mb // 2, wait=1); im2 = shot("d99_%s_%s_menu" % (tag, label))
            for k, it in enumerate(items):
                ok, got, want = region_matches(im2, hx + 12, mb + 2 + k * item_h + (item_h - 8) // 2 - 4, it, tw)   # DAY103: GUI_TEXT_Y
                check("[%s %s] Help popup item '%s' pixel-identical" % (tag, label, it), ok, (got, want))
            click(g, 700, 500, wait=1)
    LANGS = [(0, "en", "", "", ()), (0, "zh-CN", "终端", "帮助", ("帮助", "版本")), (1, "zh-TW", "終端", "說明", ("說明", "版本"))]
    cmd("ui en")
    base = shot("d99_classic")
    classic_bar = [[base.getpixel((x, y)) for x in range(0, 640)] for y in range(0, 20)]
    chrome("classic", 20, 18, 0, LANGS[:1])
    cmd("ui zh"); chrome("classic", 20, 18, 0, LANGS[1:2])
    cmd("lang zh-TW"); chrome("classic", 20, 18, 0, LANGS[2:3])
    cmd("lang zh-CN"); cmd("ui hidpi on")
    chrome("hidpi", 26, 24, 0, LANGS[1:2])
    hb = shot("d99_hbar"); check("hidpi: menu bar is 26 px (divider row 25 differs from row 27)", hb.getpixel((300, 25)) != hb.getpixel((300, 27)))
    cmd("ui hidpi off"); cmd("ui en")
    back = shot("d99_back"); back_bar = [[back.getpixel((x, y)) for x in range(0, 640)] for y in range(0, 20)]
    check("hidpi off + ui en: the classic 20 px menu bar is pixel-identical again", back_bar == classic_bar)
finally:
    g.close()
# ---- text part: the glyph cache pays off ----
import re
m = Machine("build-text/d98.img", "d98t", gui=False, cdrom="lumaos-5.0-text.iso") if os.path.exists("build-text/d98.img") else None
if m is None:
    with open("build-text/d98.img", "wb") as f: f.truncate(131072 * 512)
    m = Machine("build-text/d98.img", "d98t", gui=False, cdrom="lumaos-5.0-text.iso")
try:
    m.wait_for("Type 'help'", timeout=90); time.sleep(1)
    m.line("font -b", 6); sc = re.sub(r"\s+", " ", m.screen())
    mm = re.search(r"cold \(no cache\) (\d+) ms, warm \(cached\) (\d+) ms", sc)
    check("font -b prints cold/warm timings", bool(mm), sc[-300:])
    if mm:
        cold, warm = int(mm.group(1)), int(mm.group(2))
        check("cached drawing is clearly faster (cold %d ms vs warm %d ms, >= 3x)" % (cold, warm), cold >= 3 * max(warm, 1) and cold > 0)
    m.line("font", 2); sc = re.sub(r"\s+", "", m.screen())
    mm = re.search(r"glyphcache:(\d+)hits,(\d+)misses", sc)
    check("`font` shows the cache counters (hits > misses after the benchmark)", bool(mm) and int(mm.group(1)) > int(mm.group(2)) > 0, sc[-200:])
finally:
    m.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
