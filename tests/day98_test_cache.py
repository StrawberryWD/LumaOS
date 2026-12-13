"""tests/day98_test_cache.py - Day 98 (glyph cache, `font -b`) + 98b (HiDPI chrome: `ui hidpi on`). [text part: the cache pays off; GUI part: HiDPI bars use the 24-dot font at native size, layout follows, off restores the classic pixels]. Derived from day97_test_chrome.py - Day 97: the built-in GUI chrome (menu bar, popup menus, window title bars) draws Chinese with the 24-dot font
scaled to 14 px. `ui zh` switches the GUI text language; the charset follows `lang` (zh-CN Simplified / zh-TW Traditional).
The screenshot is compared glyph for glyph with a host re-implementation of the scaling (see font24.c draw_glyph_scaled). Needs ./build.sh."""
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
H = 14
def setH(h):
    global H; H = h
asc = open("resources/fonts/asc24.bin", "rb").read(); hzk = open("resources/fonts/hzk24.bin", "rb").read(); hzkt = open("resources/fonts/hzk24t.bin", "rb").read()
ent = mkcharmap.entries("big5")
def src_glyph(ch, tw):
    """(w, rows as list of ints) of the 24-dot glyph; fallback: active charset first, then the other"""
    cp = ord(ch)
    if cp < 128: return asc[cp], [int(r, 2) for r in mkfont24.glyph_ascii(asc, cp)]
    def cn():
        try: b = ch.encode("gb2312")
        except UnicodeEncodeError: return None
        o = ((b[0] - 0xA1) * 94 + (b[1] - 0xA1)) * 72; return hzk[o:o + 72]
    def t():
        if cp not in ent: return None
        o = ent[cp] * 72; return hzkt[o:o + 72]
    for f in ((t, cn) if tw else (cn, t)):
        d = f()
        if d: return 24, [int.from_bytes(d[r * 3:r * 3 + 3], "big") for r in range(24)]
    raise KeyError(ch)
def scaled(ch, tw):
    w, rows = src_glyph(ch, tw); ow = max(1, (w * H + 12) // 24); ink = set()
    for oy in range(H):
        sy0 = oy * 24 // H; sy1 = min(24, ((oy + 1) * 24 + H - 1) // H)
        for ox in range(ow):
            sx0 = ox * w // ow; sx1 = min(w, ((ox + 1) * w + ow - 1) // ow); n = k = 0
            for sy in range(sy0, sy1):
                for sx in range(sx0, sx1):
                    n += 1; k += (rows[sy] >> (w - 1 - sx)) & 1
            if n and k * 100 >= 40 * n: ink.add((ox, oy))
    return ow, ink
def text_ink(text, tw, bold=False):
    x = 0; ink = set()
    for ch in text:
        ow, g = scaled(ch, tw); ink |= {(x + i, j) for i, j in g}
        if bold: ink |= {(x + i + 1, j) for i, j in g}
        x += ow
    return x, ink
def width(text, tw): return text_ink(text, tw)[0]

src = open("tests/day82_test_demo.py").read()
exec(src[src.index("def move_to"):src.index("DOCK_TERM, DOCK_FILES")])
g = Machine(None, "d97", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso", hd=False)
try:
    time.sleep(25)
    click(g, 24, 47, wait=2)                              # Terminal
    def shot(name):
        move_to(g, 790, 445); time.sleep(0.5); g.png("build-text/%s.png" % name); return Image.open("build-text/%s.png" % name).convert("RGB")
    def region_matches(im, x, y, text, tw, bold=False):
        w, want = text_ink(text, tw, bold); bg = im.getpixel((x - 1, y - 1)); got = set()
        for j in range(H):
            for i in range(w + 1):
                if im.getpixel((x + i, y + j)) != bg: got.add((i, j))
        return got == want, len(got), len(want)
    def cmd(c, t=3): g.type(c); g.key("ret"); time.sleep(t)
    # ---- English UI is untouched: the app name is drawn with the 8x8 font (no 14 px glyph rows beyond the 8x8 box) ----
    im = shot("d97en")
    ok_en = all(im.getpixel((91 + i, 3 + j)) == im.getpixel((90, 2)) for i in range(0, 60) for j in (0, 1)) 
    check("ui en (default): menu bar text starts at y=6 (8x8 font), nothing at y=3..4", ok_en)
    cmd("ui zh")
    base = shot("d98_classic")
    classic_bar = [[base.getpixel((x, y)) for x in range(0, 640)] for y in range(0, 20)]
    cmd("ui hidpi on")
    setH(24)
    im = shot("d98_hidpi")
    lw = sum(asc[ord(c)] for c in "LumaOS")
    ax = 26 + lw + 4 + 6
    for (tw, label, app, help_) in ((0, "zh-CN", "终端", "帮助"), (1, "zh-TW", "終端", "說明")):
        if tw: cmd("lang zh-TW"); im = shot("d98_hidpi_tw")
        hx = ax + width(app, tw) + 14
        ok, got, want = region_matches(im, ax + 7, 4, app, tw, bold=True)
        check("[hidpi %s] menu bar app name '%s' (bold, native 24 px) pixel-identical" % (label, app), ok, (got, want))
        ok, got, want = region_matches(im, hx + 7, 4, help_, tw)
        check("[hidpi %s] menu bar '%s' pixel-identical" % (label, help_), ok, (got, want))
        click(g, hx + 5, 12, wait=1); im2 = shot("d98_menu_" + label)
        for k, it in enumerate((help_, "版本")):
            ok, got, want = region_matches(im2, hx + 12, 30 + 2 + k * 28 + (28 - 8) // 2 + 1 - 8 + 1, it, tw)
            check("[hidpi %s] Help popup item '%s' (28 px rows) pixel-identical" % (label, it), ok, (got, want))
        click(g, 700, 500, wait=1)
    # menu bar is 30 px high: the desktop starts below it
    check("hidpi: bar is 30 px (divider line row 29 differs from row 31)", im.getpixel((300, 29)) != im.getpixel((300, 31)))
    cmd("lang zh-CN"); cmd("ui hidpi off"); setH(14)
    im = shot("d98_back")
    back_bar = [[im.getpixel((x, y)) for x in range(0, 640)] for y in range(0, 20)]
    check("hidpi off: the classic 20 px menu bar is pixel-identical again", back_bar == classic_bar)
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
