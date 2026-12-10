#!/usr/bin/env python3
"""tools/mkfont24.py - DAY92: generate the 24-dot bitmap fonts LumaOS 5.1 uses for the Chinese desktop.

    python3 tools/mkfont24.py -o resources/fonts            # writes asc24.bin + hzk24.bin (needs Noto Sans CJK, SIL OFL 1.1)
    python3 tools/mkfont24.py --check resources/fonts       # validate sizes / print checksums

Formats (the classic Chinese DOS-era layout, so any ASC24/HZK24 file can be dropped in instead):
  asc24.bin  PROPORTIONAL (Day 95): [0,256) = advance width in pixels of each char (0 = no glyph, max 24); then 256 x 72 bytes of bitmap
             at 256 + c*72: lambda x 24, 3 bytes per row, MSB = leftmost pixel.  Total 256 + 18432 = 18688 B.
  hzk24.bin  94 areas x 94 positions x 72 bytes = 636192 B.  Glyph = 24 x 24, 3 bytes per row.
             Offset of a GB2312 character with bytes (hi, lo) = ((hi-0xA1)*94 + (lo-0xA1)) * 72.  Unassigned code points are all zero.
ASCII and Chinese bitmaps rendered from Noto Sans CJK SC (Simplified Chinese forms) and thresholded to 1 bit; the fonts are open source
(SIL Open Font License 1.1), see resources/fonts/README.txt."""
import argparse, os, sys, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image, ImageDraw, ImageFont

NOTO = "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"
TC_INDEX = 3                                  # Traditional (Taiwan) glyph forms
SC_INDEX = 2                                  # collection order: JP KR SC TC HK
ASC_BYTES, HZK_BYTES = 256 + 256 * 72, 94 * 94 * 72
THRESH = 112

def render(font, ch, w, h, base):
    im = Image.new("L", (w, h), 0)
    ImageDraw.Draw(im).text((0, base), ch, font=font, fill=255, anchor="ls")
    return im

def pack(im, w, h, bytes_per_row):
    px = im.load(); out = bytearray()
    for y in range(h):
        bits = 0
        for x in range(bytes_per_row * 8):
            bits = (bits << 1) | (1 if x < w and px[x, y] >= THRESH else 0)
        out += bits.to_bytes(bytes_per_row, "big")
    return bytes(out)

def build(path_ttc=NOTO):
    full = ImageFont.truetype(path_ttc, 24, index=SC_INDEX)
    half = ImageFont.truetype(path_ttc, 24, index=SC_INDEX)
    asc = bytearray(ASC_BYTES)
    asc = bytearray(ASC_BYTES)
    prop = ImageFont.truetype(path_ttc, 22, index=SC_INDEX)    # same family as the Chinese glyphs; ASCII is proportional (i l 1 narrow, m W wide)
    for c in range(32, 127):
        adv = max(3, min(24, int(round(prop.getlength(chr(c)))) + 1))     # +1 = letter spacing
        im = Image.new("L", (24, 24), 0)
        ImageDraw.Draw(im).text((0, 19), chr(c), font=prop, fill=255, anchor="ls")
        asc[c] = adv
        asc[256 + c * 72:256 + (c + 1) * 72] = pack(im, 24, 24, 3)
    hzk = bytearray(HZK_BYTES)
    for qu in range(1, 95):
        for wei in range(1, 95):
            try: ch = bytes([0xA0 + qu, 0xA0 + wei]).decode("gb2312")
            except UnicodeDecodeError: continue
            im = render(full, ch, 24, 24, 21)
            off = ((qu - 1) * 94 + (wei - 1)) * 72
            hzk[off:off + 72] = pack(im, 24, 24, 3)
    return bytes(asc), bytes(hzk)

def ascii_width(asc, c): return asc[c]
def build_traditional(path_ttc=NOTO):
    """hzk24t.bin: 13706 Big5 characters in code point order (index = rank, see tools/mkcharmap.py), 72 B each = 986832 B."""
    import mkcharmap
    ent = mkcharmap.entries("big5"); font = ImageFont.truetype(path_ttc, 24, index=TC_INDEX)
    out = bytearray(len(ent) * 72)
    for cp, rank in ent.items(): out[rank * 72:(rank + 1) * 72] = pack(render(font, chr(cp), 24, 24, 21), 24, 24, 3)
    return bytes(out)

def glyph_ascii(asc, c):          # rows as binary strings of the glyph's own width
    w = asc[c]
    return [format(int.from_bytes(asc[256 + c * 72 + r * 3:256 + c * 72 + r * 3 + 3], "big") >> (24 - w), "0%db" % w) for r in range(24)]

def glyph_hz(hzk, hi, lo):
    off = ((hi - 0xA1) * 94 + (lo - 0xA1)) * 72
    return [format(int.from_bytes(hzk[off + r * 3:off + r * 3 + 3], "big"), "024b") for r in range(24)]

def check(d):
    asc = open(os.path.join(d, "asc24.bin"), "rb").read(); hzk = open(os.path.join(d, "hzk24.bin"), "rb").read()
    assert len(asc) == ASC_BYTES, "asc24.bin must be %d bytes" % ASC_BYTES
    assert len(hzk) == HZK_BYTES, "hzk24.bin must be %d bytes" % HZK_BYTES
    print("asc24.bin %d B crc32 %08X" % (len(asc), zlib.crc32(asc)))
    print("hzk24.bin %d B crc32 %08X" % (len(hzk), zlib.crc32(hzk)))

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("-o"); ap.add_argument("--check"); ap.add_argument("--show"); ap.add_argument("--traditional", action="store_true")
    a = ap.parse_args()
    if a.o and a.traditional:
        os.makedirs(a.o, exist_ok=True); t = build_traditional(); open(os.path.join(a.o, "hzk24t.bin"), "wb").write(t)
        print("hzk24t.bin %d B crc32 %08X" % (len(t), zlib.crc32(t)))
    elif a.o:
        os.makedirs(a.o, exist_ok=True); asc, hzk = build()
        open(os.path.join(a.o, "asc24.bin"), "wb").write(asc); open(os.path.join(a.o, "hzk24.bin"), "wb").write(hzk)
        check(a.o)
    elif a.check: check(a.check)
    else: ap.print_help()
