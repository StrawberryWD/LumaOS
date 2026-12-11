"""tests/day94_test_glyph.py - Day 94: font_get_glyph(). `glyph A` / `glyph U+4E2D` print the glyph the kernel returns; the host
renders the same code points from resources/fonts (tools/mkfont24.py layout) and the art must be identical.
Also `glyph -t` (UTF-8 decoder + all 7445 GB2312 table entries). Needs LUMAOS_TEXT=1 ./build.sh."""
import os, re, sys, time
sys.path.insert(0, os.path.dirname(__file__)); sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from day43_helpers import Machine
import mkfont24
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
asc = open("resources/fonts/asc24.bin", "rb").read(); hzk = open("resources/fonts/hzk24.bin", "rb").read()
def host(cp):
    if 32 <= cp <= 126: return [r.replace("1", "#").replace("0", ".") for r in mkfont24.glyph_ascii(asc, cp)]
    b = chr(cp).encode("gb2312"); return [r.replace("1", "#").replace("0", ".") for r in mkfont24.glyph_hz(hzk, b[0], b[1])]
m = Machine(None, "d94", gui=False, cdrom="lumaos-5.0-text.iso")
try:
    m.wait_for("Type 'help'", timeout=90); time.sleep(1)
    def art(arg, w, h):
        out = []
        for half in "01":
            m.line("glyph %s %s" % (arg, half), 2); lines = [l.strip() for l in m.screen().splitlines()]
            out += [l for l in lines if re.fullmatch(r"[#.]{%d}" % w, l)][-h // 2:]
        return out
    for arg, cp, w in (("A", 65, 0), ("m", 109, 0), ("i", 105, 0), ("W", 87, 0), ("~", 126, 0), ("U+4E2D", 0x4E2D, 24), ("U+4F60", 0x4F60, 24), ("U+FF0C", 0xFF0C, 24), ("U+3002", 0x3002, 24), ("U+30FB", 0x30FB, 24), ("U+0101", 0x101, 24)):
        if w == 0: w = asc[cp]
        got = art(arg, w, 24); want = host(cp)
        check("glyph %s (U+%04X) identical to the host rendering of the resource file" % (arg, cp), got == want, "\n".join(got) + "\n--\n" + "\n".join(want))
    m.line("glyph U+4E2D 0", 2); s = m.screen()
    check("'中' is 24x24, hanzi are 24 wide", "U+4e2d24x24" in re.sub(r"\s+", "", s))
    m.line("glyph U+9FA5", 2); check("U+9FA5 (not in GB2312) is reported as not available", "notavailable" in re.sub(r"\s+", "", m.screen()))
    m.line("glyph U+0080", 2); check("U+0080 is not available", "notavailable" in re.sub(r"\s+", "", m.screen()))
    m.line("glyph -t", 3); s = re.sub(r"\s+", "", m.screen())
    check("glyph -t: utf8 7 checks 0 bad", "utf87checks,0bad" in s, s[-200:])
    check("glyph -t: 16267 glyphs found (GB2312 7445 + Big5 13706, union via the DAY97 fallback), 1 blank (U+3000)", "GB2312glyphsfound16267(blank1)" in s, s[-200:])
finally:
    m.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
