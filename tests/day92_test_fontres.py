"""tests/day92_test_fontres.py - Day 92: asc24.bin / hzk24.bin are system resources.
  1. resources/fonts files: exact sizes, 'A' / 'Z' / a Hanzi / punctuation render, unassigned GB2312 code points are blank
  2. the ISO (GUI + text build) carries FONTS/ASC24.BIN and FONTS/HZK24.BIN byte for byte (own ISO9660 reader)
  3. the installer copies them: asc24.bin as one file, hzk24.bin as 4 parts (LMFS 1.0 files max 264 KB) that concatenate to the original
Needs ./build.sh and LUMAOS_TEXT=1 ./build.sh."""
import mmap, os, struct, sys, time
sys.path.insert(0, os.path.dirname(__file__)); sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from day43_helpers import Machine
import lmfscheck, mkfont24
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
asc14, hz14, hz14t = [open("resources/fonts/%s.bin" % n, "rb").read() for n in ("asc14", "hzk14", "hzk14t")]; hzkt = open("resources/fonts/hzk24t.bin", "rb").read(); check("hzk24t.bin is 986832 bytes (13706 x 72)", len(hzkt) == 986832)
asc = open("resources/fonts/asc24.bin", "rb").read(); hzk = open("resources/fonts/hzk24.bin", "rb").read()
check("asc24.bin is 18688 bytes (256 widths + 256x72)", len(asc) == 18688); check("hzk24.bin is 636192 bytes", len(hzk) == 636192)
ones = lambda rows: sum(r.count("1") for r in rows)
check("ASCII 'A' has pixels, space is blank, 'A' != 'B'", ones(mkfont24.glyph_ascii(asc, 65)) > 40 and ones(mkfont24.glyph_ascii(asc, 32)) == 0 and 3 < asc[ord("i")] < asc[ord("m")] <= 24 and mkfont24.glyph_ascii(asc, 65) != mkfont24.glyph_ascii(asc, 66))
check("GB2312 '中' (D6D0) and '你' (C4E3) render", ones(mkfont24.glyph_hz(hzk, 0xD6, 0xD0)) > 100 and ones(mkfont24.glyph_hz(hzk, 0xC4, 0xE3)) > 100)
check("GB2312 '，' (A3AC) renders small, '。' (A1A3) renders", 3 < ones(mkfont24.glyph_hz(hzk, 0xA3, 0xAC)) < 60 and ones(mkfont24.glyph_hz(hzk, 0xA1, 0xA3)) > 3)
check("unassigned code point (area 10, A "+"AA A1) is blank", ones(mkfont24.glyph_hz(hzk, 0xAA, 0xA1)) == 0)
nz = sum(1 for i in range(0, len(hzk), 72) if any(hzk[i:i + 72]))
check("about 7000 GB2312 glyphs present (6763 hanzi + symbols)", 7400 < nz < 8000, nz)

def iso_files(path):
    d = open(path, "rb").read()
    def rec(lba, size, prefix, out):
        pos = lba * 2048; end = pos + size
        while pos < end:
            n = d[pos]
            if n == 0: pos = (pos // 2048 + 1) * 2048; continue
            flags = d[pos + 25]; nl = d[pos + 32]; name = d[pos + 33:pos + 33 + nl].decode("latin1")
            elba = struct.unpack_from("<I", d, pos + 2)[0]; esz = struct.unpack_from("<I", d, pos + 10)[0]
            if name not in ("\x00", "\x01"):
                name = name.split(";")[0]
                if flags & 2: rec(elba, esz, prefix + name + "/", out)
                else: out[prefix + name] = d[elba * 2048:elba * 2048 + esz]
            pos += n
    root = struct.unpack_from("<II", d, 16 * 2048 + 156 + 2)
    out = {}; rec(root[0], struct.unpack_from("<I", d, 16 * 2048 + 156 + 10)[0], "", out); return out
for iso in ("lumaos-5.0.iso", "lumaos-5.0-text.iso"):
    f = iso_files(iso)
    check("%s: FONTS/ASC24.BIN identical" % iso, f.get("FONTS/ASC24.BIN") == asc)
    check("%s: FONTS/HZK24.BIN identical" % iso, f.get("FONTS/HZK24.BIN") == hzk)
    check("%s: FONTS/HZK24T.BIN (Traditional) identical" % iso, f.get("FONTS/HZK24T.BIN") == hzkt)
    for nm, ref in (("ASC14", asc14), ("HZK14", hz14), ("HZK14T", hz14t)):
        check("%s: FONTS/%s.BIN (DAY99 UI font) identical" % (iso, nm), f.get("FONTS/%s.BIN" % nm) == ref)
    check("%s: the old FONTS/SYS8X8.FNT is still there" % iso, "FONTS/SYS8X8.FNT" in f)

HD = "build-text/d92-disk.img"
with open(HD, "wb") as fh: fh.truncate(131072 * 512)
m = Machine(HD, "d92", gui=False, cdrom="lumaos-5.0-text.iso")
try:
    m.wait_for("Type 'help'", timeout=90); time.sleep(1)
    for c, w in (("disks -m --force", 3), ("disks -f --force", 6), ("disks -c --force", 24)): m.line(c, w)
    s = m.screen()
    check("installer copy reports verified", "verified" in s.replace("\n", ""), s[-400:])
finally:
    m.close()
f = open(HD, "rb"); vol = lmfscheck.Volume(mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ), 2048)
def find(path):
    ino = 0
    for part in path.split("/"):
        ino = next(i for n, i, _ in vol.dirents(vol.inode(ino)) if n == part)
    return vol.read(vol.inode(ino))
check("System/Fonts/asc24.bin on the target equals the source", find("System/Fonts/asc24.bin") == asc)
parts = [find("System/Fonts/hzk24.bin.%d" % i) for i in range(4)]
check("hzk24.bin.0..3 are 159048 bytes each", all(len(p) == 159048 for p in parts))
check("hzk24.bin.0..3 concatenate to hzk24.bin", b"".join(parts) == hzk)
pt = [find("System/Fonts/hzk24t.bin.%d" % i) for i in range(7)]
check("hzk24t.bin.0..6: six parts of 159048 B + a shorter last one", all(len(x) == 159048 for x in pt[:6]) and len(pt[6]) == 986832 - 6 * 159048)
check("hzk24t.bin.0..6 concatenate to hzk24t.bin", b"".join(pt) == hzkt)
check("System/Fonts/asc14.bin on the target equals the source", find("System/Fonts/asc14.bin") == asc14)
p14 = [find("System/Fonts/hzk14.bin.%d" % i) for i in range(3)]
check("hzk14.bin.0..2 (131072 B parts, last shorter) concatenate to hzk14.bin", b"".join(p14) == hz14 and len(p14[0]) == 131072 and len(p14[2]) == 282752 - 2 * 131072)
p14t = [find("System/Fonts/hzk14t.bin.%d" % i) for i in range(4)]
check("hzk14t.bin.0..3 concatenate to hzk14t.bin", b"".join(p14t) == hz14t and len(p14t[0]) == 131072 and len(p14t[3]) == 438592 - 3 * 131072)
check("System/Fonts/sys8x8.fnt still copied", len(find("System/Fonts/sys8x8.fnt")) > 700)
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
