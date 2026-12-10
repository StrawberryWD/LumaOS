"""tests/day93_test_fontload.py - Day 93: the kernel loads asc24.bin + hzk24.bin into the font arena.
  live CD (also with -m 32) : boot log "[live] font24: ... loaded", `font` prints Font24 + the FNV-1a checksum that the host computes from resources/fonts
  installed disk, no CD     : same checksum from HD0 (hzk24 re-assembled from the 4 parts by the kernel)
  pginfo                    : frame pool is the new size (1792), nothing leaked
Needs LUMAOS_TEXT=1 ./build.sh."""
import os, re, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from day43_helpers import Machine
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
sq = lambda s: re.sub(r"\s+", "", s)
data = open("resources/fonts/asc24.bin", "rb").read() + open("resources/fonts/hzk24.bin", "rb").read()
h = 2166136261
for b in data: h = ((h ^ b) * 16777619) & 0xFFFFFFFF
WANT = "0x%08x" % h
print("host FNV-1a of asc24+hzk24 =", WANT)
ISO = "lumaos-5.0-text.iso"
HD = "build-text/d93-disk.img"
with open(HD, "wb") as f: f.truncate(131072 * 512)

for mem in (256, 32):
    m = Machine(HD, "d93l%d" % mem, gui=False, cdrom=ISO, extra=["-m", str(mem)])
    try:
        boot = m.wait_for("Type 'help'", timeout=90); time.sleep(1)
        check("[live -m %d] boot log: font24 loaded from CD0/FONTS" % mem, "font24:asc24+hzk24loadedfromCD0/FONTS" in sq(boot) or "font24:asc24+hzk24loaded" in sq(boot), boot[-500:])
        m.line("font", 2); s = m.screen()
        check("[live -m %d] `font` shows Font24 with the host checksum" % mem, "Font24" in s and WANT in s, s[-500:])
        if mem == 256:
            m.line("pginfo", 2); s = m.screen()
            check("pginfo: frame pool 1792 of 1792", "1792of1792" in sq(s), s[-300:])
            for c, w in (("disks -m --force", 3), ("disks -f --force", 6), ("disks -c --force", 24), ("disks -b --force", 10)): m.line(c, w)
    finally:
        m.close()

m = Machine(HD, "d93h", gui=False)                                      # installed disk, no CD
try:
    boot = m.wait_for("Type 'help'", timeout=90); time.sleep(1)
    check("[disk] boot log: font24 loaded from HD0/System/Fonts", "font24:asc24+hzk24loadedfromHD0/System/Fonts" in sq(boot), boot[-600:])
    m.line("font", 2); s = m.screen()
    check("[disk] `font` shows the same checksum (4 parts re-assembled)", WANT in s, s[-500:])
finally:
    m.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
