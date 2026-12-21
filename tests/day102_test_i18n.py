"""tests/day102_test_i18n.py - Day 102: Settings / Info / Help / Version follow the GUI language. Default is Chinese; Settings has a
Language row (EN | 中文) that does the same as `ui en|zh`; `lang zh-TW` switches the text to Traditional; the text windows use the crisp
14 px font for Chinese and keep the 8x8 font for English."""
import os, sys, time
sys.path.insert(0, os.path.dirname(__file__)); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from PIL import Image, ImageChops
from day43_helpers import *
from day43_helpers import Machine
src = open("tests/day82_test_demo.py").read()
exec(src[src.index("def move_to"):src.index("DOCK_TERM, DOCK_FILES")])
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
os.makedirs("build-text", exist_ok=True)
g = Machine(None, "d102", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso", hd=False)
def shot(n):
    move_to(g, 790, 445); time.sleep(0.4); p = "build-text/d102_%s.png" % n; g.png(p); return Image.open(p).convert("RGB")
def differ(a, b, box):
    d = ImageChops.difference(a.crop(box), b.crop(box)).convert("L")
    return sum(d.histogram()[41:])
def dark_rows(im, box):                    # rows (of the crop) that hold text pixels: the row pitch tells 10 px (8x8) from 18 px (14 px font)
    px = im.load(); rows = []
    for y in range(box[1], box[3]):
        if any(sum(px[x, y]) < 200 for x in range(box[0], box[2])): rows.append(y)
    return rows
def close_top():                           # Esc closes the focused text window
    g.send("sendkey esc", 0.5); time.sleep(0.8)
def groups(im, box):                       # number of text lines in the crop (runs of rows with dark pixels)
    rows = dark_rows(im, box); n = 0; last = -9
    for y in rows:
        if y - last > 2: n += 1
        last = y
    return n
def text_window(cmd, name):
    g.line(cmd, 3.5); im = shot(name)
    g.send("sendkey esc", 0.5); time.sleep(1.0)
    return im
try:
    g.wait_for("Type 'help'", timeout=150); time.sleep(2)
    g.line("ui", 1.5); check("default language is Chinese", g.wait_for("ui language: zh", timeout=10))
    BOX = (150, 45, 640, 380)
    hz = text_window("help", "help_zh"); nz = groups(hz, BOX)
    check("help in Chinese: 14 px font with 18 px rows (15..22 text lines in the window)", 15 <= nz <= 22, nz)
    vz = text_window("version", "version_zh"); iz = text_window("info", "info_zh")
    check("version / info windows open in Chinese too", groups(vz, BOX) >= 8 and groups(iz, BOX) >= 10, (groups(vz, BOX), groups(iz, BOX)))
    g.line("ui en", 1.5); he = text_window("help", "help_en"); ne = groups(he, BOX)
    check("help in English keeps the 8x8 font (more, denser lines)", ne > nz + 5, (ne, nz))
    check("help in English differs from help in Chinese", differ(hz, he, BOX) > 500, differ(hz, he, BOX))
    g.line("ui zh", 1.5)
    g.line("lang zh-TW", 4); ht = text_window("help", "help_tc")
    check("help in zh-TW (Traditional) differs from zh-CN (Simplified) but has the same layout", differ(hz, ht, BOX) > 200 and abs(groups(ht, BOX) - nz) <= 1, (differ(hz, ht, BOX), groups(ht, BOX), nz))
    g.line("lang zh-CN", 4)
    # ---- Settings: Language row = EN | 简体中文 | 正體中文
    click(g, 40, 10, 1.0); click(g, 60, 44, 1.5)
    sz = shot("settings_zh")
    LX = {"EN": 214, "SC": 270, "TC": 346}   # segment centres on the Language row (y = 96)
    click(g, LX["EN"], 96, 1.5)
    g.line("ui", 1.5); check("Settings EN segment switches the UI to English", g.wait_for("ui language: en", timeout=10))
    se = shot("settings_en")
    check("Settings labels change with the language (pixels differ)", differ(sz, se, (88, 40, 390, 230)) > 200, differ(sz, se, (88, 40, 390, 230)))
    click(g, LX["TC"], 96, 2.5)
    g.line("lang", 2); check("Settings 正體中文 segment selects zh-TW and Chinese UI", g.wait_for("language: zh-TW", timeout=10))
    g.line("ui", 1.5); check("... and the UI is Chinese again", g.wait_for("ui language: zh", timeout=10))
    stc = shot("settings_tc")
    check("Traditional Settings differs from Simplified (labels use different glyphs)", differ(sz, stc, (88, 40, 390, 230)) > 100, differ(sz, stc, (88, 40, 390, 230)))
    click(g, LX["SC"], 96, 2.5)
    g.line("lang", 2); check("Settings 简体中文 segment selects zh-CN", g.wait_for("language: zh-CN", timeout=10))
finally:
    g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
