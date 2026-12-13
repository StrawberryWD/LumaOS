#!/usr/bin/env python3
"""tools/mkfont14.py - DAY99: the crisp UI font (title bars, menus, tooltips): Noto Sans CJK rendered by FreeType at 14 px WITH hinting,
1 bit per pixel, straight into a 16 x 16 cell (no scaling down from the 24-dot font: that looked blurry).

    python3 tools/mkfont14.py -o resources/fonts      # asc14.bin + hzk14.bin + hzk14t.bin

  asc14.bin   [0,256) advance width of each char (0 = none), then 256 x 32 B: 16 rows x 2 bytes, MSB = leftmost. 256 + 8192 = 8448 B
  hzk14.bin   GB2312 94 x 94 x 32 B (index (area-1)*94 + pos-1) = 282752 B       (Simplified forms, Noto Sans CJK SC)
  hzk14t.bin  13706 Big5 characters in code point order (index = rank, see mkcharmap.py) x 32 B = 438592 B  (Traditional, Noto Sans CJK TC)
CJK advance is CELL_ADV = 15 px (14 px glyph + 1 px gap), set in the kernel. Fonts: SIL OFL 1.1 (resources/fonts/README.txt)."""
import argparse, os, sys, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image, ImageDraw, ImageFont

NOTO = "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"
SC, TC = 2, 3
SIZE, BASE = 14, 13                 # pixel size, baseline row in the 16-row cell
ASC_BYTES, HZK_BYTES, HZKT_GLYPHS = 256 + 256 * 32, 94 * 94 * 32, 13706
THRESH = 128

def cell(font, ch):
    im = Image.new("1", (16, 16), 0)
    d = ImageDraw.Draw(im); d.fontmode = "1"                 # monochrome rasteriser = hinted, no anti-alias grey
    d.text((0, BASE), ch, font=font, fill=1, anchor="ls")
    px = im.load(); out = bytearray()
    for y in range(16):
        bits = 0
        for x in range(16): bits = (bits << 1) | (1 if px[x, y] else 0)
        out += bits.to_bytes(2, "big")
    return bytes(out)

def build_asc():
    f = ImageFont.truetype(NOTO, SIZE, index=SC); asc = bytearray(ASC_BYTES)
    for c in range(32, 127):
        asc[c] = max(3, min(16, int(round(f.getlength(chr(c)))) + 1))
        asc[256 + c * 32:256 + c * 32 + 32] = cell(f, chr(c))
    return bytes(asc)

def build_hzk():
    f = ImageFont.truetype(NOTO, SIZE, index=SC); out = bytearray(HZK_BYTES)
    for qu in range(1, 95):
        for wei in range(1, 95):
            try: ch = bytes([0xA0 + qu, 0xA0 + wei]).decode("gb2312")
            except UnicodeDecodeError: continue
            o = ((qu - 1) * 94 + wei - 1) * 32; out[o:o + 32] = cell(f, ch)
    return bytes(out)

def build_hzkt():
    import mkcharmap
    ent = mkcharmap.entries("big5"); f = ImageFont.truetype(NOTO, SIZE, index=TC); out = bytearray(len(ent) * 32)
    for cp, rank in ent.items(): out[rank * 32:rank * 32 + 32] = cell(f, chr(cp))
    return bytes(out)

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("-o", required=True); a = ap.parse_args()
    os.makedirs(a.o, exist_ok=True)
    for name, data in (("asc14.bin", build_asc()), ("hzk14.bin", build_hzk()), ("hzk14t.bin", build_hzkt())):
        open(os.path.join(a.o, name), "wb").write(data); print("%s %d B crc32 %08X" % (name, len(data), zlib.crc32(data)))
