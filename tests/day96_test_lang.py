"""tests/day96_test_lang.py - Day 96: Traditional Chinese (Big5) next to Simplified (GB2312).
  host   : charmap_big5 (O(1) page table, compact index = rank by code point) is consistent with resources/fonts/hzk24t.bin
  kernel : `lang` / `lang zh-TW` / `lang zh-CN` swap the CJK font at run time (live CD AND installed disk): glyph bitmaps = host rendering,
           a traditional-only character (U+7E41 繁) is 'not available' under zh-CN and available under zh-TW, and back again;
           switching back restores the exact original checksum; unknown language is refused and the old font stays.
Needs LUMAOS_TEXT=1 ./build.sh."""
import os, re, sys, time
sys.path.insert(0, os.path.dirname(__file__)); sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from day43_helpers import Machine
import mkfont24, mkcharmap
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
sq = lambda s: re.sub(r"\s+", "", s)
hzk = open("resources/fonts/hzk24.bin", "rb").read(); hzkt = open("resources/fonts/hzk24t.bin", "rb").read()
src = open("kernel/lib/charmap_big5.c").read()
page = [int(v) for v in re.search(r"page\[256\] = \{(.*?)\};", src, re.S).group(1).replace("\n", "").split(",") if v.strip()]
data = [int(v) for v in re.search(r"data\[\d+\] = \{(.*?)\};", src, re.S).group(1).replace("\n", "").split(",") if v.strip()]
ent = mkcharmap.entries("big5")
check("Big5: 13706 characters, compact ranks 0..13705", len(ent) == 13706 and sorted(ent.values()) == list(range(13706)))
check("Big5 charmap: all 13706 lookups equal the rank (2 array reads each)", all(data[page[cp >> 8] * 256 + (cp & 255)] == rk + 1 for cp, rk in ent.items()))
blank = [cp for cp, rk in ent.items() if not any(hzkt[rk * 72:rk * 72 + 72])]
check("hzk24t.bin: every glyph has pixels except space-like ones", all(cp in (0x3000,) for cp in blank), str([hex(c) for c in blank]))
def art(rows):  return [format(int.from_bytes(rows[r * 3:r * 3 + 3], "big"), "024b").replace("1", "#").replace("0", ".") for r in range(24)]
def host_cn(cp): b = chr(cp).encode("gb2312"); o = ((b[0] - 0xA1) * 94 + (b[1] - 0xA1)) * 72; return art(hzk[o:o + 72])
def host_tw(cp): o = ent[cp] * 72; return art(hzkt[o:o + 72])
FNV = lambda d: __import__("functools").reduce(lambda h, b: ((h ^ b) * 16777619) & 0xFFFFFFFF, d, 2166136261)
asc = open("resources/fonts/asc24.bin", "rb").read()
SUM = {"zh-CN": "0x%08x" % FNV(asc + hzk), "zh-TW": "0x%08x" % FNV(asc + hzkt[:])}

def session(m, label):
    def glyph(arg):
        out = []
        for half in "01":
            m.line("glyph %s %s" % (arg, half), 2); lines = [l.strip() for l in m.screen().splitlines()]
            out += [l for l in lines if re.fullmatch(r"[#.]{24}", l)][-12:]
        return out
    m.line("lang", 2); s = sq(m.screen()); check("[%s] default language is zh-CN with the original checksum" % label, "language:zh-CN" in s and SUM["zh-CN"] in s, s[-200:])
    check("[%s] zh-CN: 體 (U+9AD4, Traditional only) falls back to the zh-TW font (DAY97)" % label, glyph("U+9AD4") == host_tw(0x9AD4))
    m.line("glyph U+9FA5", 2); check("[%s] zh-CN: U+9FA5 (in neither charset) is not available" % label, "notavailable" in sq(m.screen()))
    check("[%s] zh-CN: 中 = GB2312 bitmap" % label, glyph("U+4E2D") == host_cn(0x4E2D))
    m.line("lang zh-TW", 4); s = sq(m.screen()); check("[%s] `lang zh-TW` -> zh-TW, checksum matches the host" % label, "language:zh-TW" in s and SUM["zh-TW"] in s, s[-200:])
    check("[%s] zh-TW: 體 (U+9AD4) = Big5 bitmap" % label, glyph("U+9AD4") == host_tw(0x9AD4))
    check("[%s] zh-TW: 中 = Traditional-form bitmap" % label, glyph("U+4E2D") == host_tw(0x4E2D))
    check("[%s] zh-TW: 亚 (U+4E9A, Simplified only) falls back to the zh-CN font (DAY97)" % label, glyph("U+4E9A") == host_cn(0x4E9A))
    m.line("glyph U+9FA5", 2); check("[%s] zh-TW: U+9FA5 is not available" % label, "notavailable" in sq(m.screen()))
    m.line("lang klingon", 2); s = sq(m.screen()); check("[%s] unknown language refused, zh-TW stays" % label, "unknownlanguage" in s)
    m.line("lang", 2); check("[%s] still zh-TW after the refused switch" % label, "language:zh-TW" in sq(m.screen()))
    m.line("lang zh-CN", 4); s = sq(m.screen()); check("[%s] back to zh-CN: original checksum" % label, "language:zh-CN" in s and SUM["zh-CN"] in s, s[-200:])
    check("[%s] zh-CN again: 中 = GB2312 bitmap" % label, glyph("U+4E2D") == host_cn(0x4E2D))

HD = "build-text/d96-disk.img"
with open(HD, "wb") as f: f.truncate(131072 * 512)
m = Machine(HD, "d96l", gui=False, cdrom="lumaos-5.0-text.iso")
try:
    m.wait_for("Type 'help'", timeout=90); time.sleep(1)
    session(m, "live CD")
    for c, w in (("disks -m --force", 3), ("disks -f --force", 6), ("disks -c --force", 16), ("disks -b --force", 10)): m.line(c, w)
finally:
    m.close()
m = Machine(HD, "d96h", gui=False)
try:
    m.wait_for("Type 'help'", timeout=90); time.sleep(1)
    session(m, "installed disk")
finally:
    m.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
