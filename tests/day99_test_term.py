"""tests/day99_test_term.py - Day 99: the terminal under `ui zh` uses 8x16 cells (ASCII = 8x16 mono, Chinese = 14 px glyph, 2 cells wide).
`zhtext` prints fixed UTF-8 sample lines; the screenshot must contain each line as a pixel-exact host rendering (found by searching for
its ink mask), for zh-CN and zh-TW priority; the long line must wrap on a cell boundary; `ui en` brings the classic 8x9 terminal back."""
import os, sys, time, re
sys.path.insert(0, os.path.dirname(__file__)); sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from PIL import Image
from day43_helpers import Machine
import mkcharmap
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
hz = open("resources/fonts/hzk14.bin", "rb").read(); hzt = open("resources/fonts/hzk14t.bin", "rb").read()
ent = mkcharmap.entries("big5")
hdr = open("kernel/lib/asc8x16.h").read()
mono = [[int(v, 16) for v in re.findall(r"0x([0-9A-F]{2})", row)] for row in re.findall(r"\{(0x[^}]*)\}", hdr)]
def cell(b): return {(x, y) for y in range(16) for x in range(16) if (int.from_bytes(b[y * 2:y * 2 + 2], "big") >> (15 - x)) & 1}
def cjk(ch, tw):
    cp = ord(ch)
    def cn():
        try: b = ch.encode("gb2312")
        except UnicodeEncodeError: return None
        o = ((b[0] - 0xA1) * 94 + (b[1] - 0xA1)) * 32; return hz[o:o + 32]
    def tc(): return hzt[ent[cp] * 32:ent[cp] * 32 + 32] if cp in ent else None
    for f in ((tc, cn) if tw else (cn, tc)):
        d = f()
        if d: return cell(d)
    return None
def mask(text, tw):
    ink = set(); col = 0
    for ch in text:
        if 32 <= ord(ch) < 127:
            for y in range(16):
                for x in range(8):
                    if mono[ord(ch) - 32][y] & (0x80 >> x): ink.add((col * 8 + x, y))
            col += 1
        else:
            for (x, y) in cjk(ch, tw) or (): ink.add((col * 8 + x, y))
            col += 2
    return ink, col * 8
def find(png, ink, w):
    im = Image.open(png).convert("RGB"); px = im.load(); W, H = im.size
    pts = sorted(ink); ink = set(ink)
    for oy in range(40, H - 16):
        for ox in range(40, W - w):
            c = px[ox + pts[0][0], oy + pts[0][1]]
            if all(px[ox + x, oy + y] == c for x, y in pts) and all(px[ox + x, oy + y] != c for x in range(w) for y in range(16) if (x, y) not in ink): return ox, oy, c
    return None
g = Machine(None, "d99t", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso", hd=False)
try:
    g.wait_for("Type 'help'", timeout=150); time.sleep(2)
    L1 = "中文终端 Chinese terminal ABC abc 123"; L2 = "繁體終端 體 (zh-TW) 终端 (zh-CN)"
    g.line("ui zh", 1.5); g.line("zhtext", 2.0)
    png = g.png("build-text/d99_cn.png")
    r1 = find(png, *mask(L1, False)); check("zh-CN priority: line 1 is pixel exact (8x16 ASCII + 14 px Chinese)", r1 is not None)
    r2 = find(png, *mask(L2, False)); check("zh-CN priority: line 2 (with the Traditional fallback 體) is pixel exact", r2 is not None)
    if r1 and r2: check("line 2 is exactly one 16 px row below line 1", r2[1] - r1[1] == 16 and r2[0] == r1[0], (r1, r2))
    ink3, w3 = mask("一二三四五六七八九十一二三四五六七八九十", False)
    r3 = find(png, ink3, w3); check("long line: first 20 characters start a row at the same x", r3 is not None and r1 and r3[0] == r1[0] and r3[1] - r1[1] == 32, (r1, r3))
    g.line("lang zh-TW", 1.5); g.line("zhtext", 2.0)
    png = g.png("build-text/d99_tw.png")
    check("zh-TW priority: line 2 pixel exact", find(png, *mask(L2, True)) is not None)
    check("zh-TW priority: line 1 pixel exact (亚 style differences resolved to Big5 glyphs)", find(png, *mask(L1, True)) is not None)
    g.line("ui en", 1.5); 
    png = g.png("build-text/d99_en.png")
    check("DAY105: after `ui en`, Chinese still in the scrollback stays readable (8x16)", find(png, *mask(L1, True)) is not None)
    g.line("clear", 1.5); g.line("echo classicrow", 1.0); png = g.png("build-text/d99_en2.png")
    im = Image.open(png).convert("RGB")
    ink, w = mask("classicrow", True)
    check("DAY105: after `clear` the classic 8x9 terminal is back (no 8x16 ASCII glyphs)", find(png, ink, w) is None)
    g.line("echo hello", 1.0)
    check("shell alive after switching back", "hello" in g.gui_screen())
finally:
    g.close() if hasattr(g, "close") else None
print("\nALL PASS" if not fails else "\nFAILED: %s" % fails)
sys.exit(1 if fails else 0)
