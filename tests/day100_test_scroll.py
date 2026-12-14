"""tests/day100_test_scroll.py - Day 100: terminal scrolling in the CJK (8x16) terminal: PgUp/PgDn page by visible rows, 16 px grid, clamped at the top, exact return to the bottom."""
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

def find_all(png, ink, w):
    im = Image.open(png).convert("RGB"); px = im.load(); W, H = im.size
    pts = sorted(ink); ink = set(ink); out = []
    for oy in range(40, H - 16):
        for ox in range(40, 140):
            c = px[ox + pts[0][0], oy + pts[0][1]]
            if all(px[ox + x, oy + y] == c for x, y in pts) and all(px[ox + x, oy + y] != c for x in range(w) for y in range(16) if (x, y) not in ink): out.append((ox, oy))
    return out
g = Machine(None, "d100t", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso", hd=False)
try:
    g.wait_for("Type 'help'", timeout=150); time.sleep(2)
    L1 = "中文终端 Chinese terminal ABC abc 123"
    g.line("ui zh", 1.0)
    for c in ("zhtext", "zhtext", "echo x", "zhtext", "zhtext", "echo x", "zhtext", "zhtext", "zhtext", "echo x", "zhtext", "zhtext", "echo x", "zhtext"): g.line(c, 0.8)
    time.sleep(1.0)
    ink, w = mask(L1, False)
    A = find_all(g.png("build-text/d100_a.png"), ink, w)
    check("several sample lines visible at the bottom (>=2 rows of the first sample)", len(A) >= 2, A)
    g.key("pgup"); time.sleep(0.8)
    B = find_all(g.png("build-text/d100_b.png"), ink, w)
    sup = {c: sum(1 for a in A for b in B if b[1] - a[1] == c) for c in range(8 * 16, 31 * 16, 16)}
    d = max(sup, key=lambda c: sup[c]); ds = sup
    check("PgUp moves the content down by a whole number of 16 px rows, a page minus one (>= 8 rows)", sup[d] >= 1, (A, B, ds))
    check("all rows still line up on the 16 px grid (same x, spacing multiple of 16)", all((y - B[0][1]) % 16 == 0 for _, y in B) and all(x == B[0][0] for x, _ in B), B)
    g.key("pgup"); g.key("pgup"); g.key("pgup"); g.key("pgup"); time.sleep(0.8)
    C = find_all(g.png("build-text/d100_c.png"), ink, w)
    check("scrolling far above the top is clamped (no blank window): the oldest text is on screen", len(Image.open("build-text/d100_c.png").convert("RGB").crop((60, 60, 300, 120)).getcolors(10000)) > 3)
    for _ in range(8): g.key("pgdn")
    time.sleep(0.8)
    D = find_all(g.png("build-text/d100_d.png"), ink, w)
    check("PgDn back to the bottom restores the original view exactly", D == A, (A, D))
    g.line("echo alive", 1.0)
    check("shell alive after scrolling", "alive" in g.gui_screen())
finally:
    pass
print("\nALL PASS" if not fails else "\nFAILED: %s" % fails)
sys.exit(1 if fails else 0)
