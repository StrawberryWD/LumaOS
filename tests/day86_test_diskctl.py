"""tests/day86_test_diskctl.py - Day 86: disk probing + the restricted raw-disk syscalls (text build, live CD + blank 64 MB disk).
    python3 tests/day86_test_diskctl.py   (needs LUMAOS_TEXT=1 ./build.sh)
  disks.sw lists the disk (IDENTIFY: model, capacity) and its (empty) partition table; `disks -r` reads sectors;
  `disks -w` writes only in Live mode (CD boot) and the data really lands in the disk image;
  out-of-range LBA fails; a hard-disk boot (no CD) refuses writes with EPERM."""
import os, re, subprocess, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from day43_helpers import Machine
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
def has(s, *w): q = re.sub(r"\s+", "", s); return all(re.sub(r"\s+", "", x) in q for x in w)

HD = "build-text/d86-blank.img"
SECT = 131072                                  # 64 MB
with open(HD, "wb") as f: f.truncate(SECT * 512)
ISO = "lumaos-5.0-text.iso"
m = Machine(HD, "d86a", gui=False, cdrom=ISO)
try:
    check("live CD boots (text)", "Type 'help'" in m.wait_for("Type 'help'", timeout=90))
    time.sleep(1)
    m.line("disks", 2.0); s = m.screen()
    check("disks: lists Disk 0 with the QEMU model", has(s, "Disk0:", "QEMUHARDDISK"), s[-400:])
    check("disks: capacity 64 MB / 131072 sectors", has(s, "131072sectors", "(64MB)"), s[-400:])
    check("disks: blank disk has no partition table", has(s, "nopartitiontable"), s[-400:])
    m.line("clear", 0.4)
    m.line("disks -w 5000 165 --force", 2.0); s = m.screen()
    check("live mode: write succeeds", has(s, "wroteLBA5000"), s[-300:])
    m.line("disks -r 5000", 1.5); s = m.screen()
    check("read back = 0xa5 pattern", has(s, "LBA5000:", "a5a5a5a5", "...a5a5"), s[-300:])
    m.line("clear", 0.4)
    m.line("disks -w 131072 1 --force", 1.5); s = m.screen()
    check("write past the end of the disk fails", has(s, "writefailed"), s[-300:])
    m.line("disks -r 131071", 1.5); s = m.screen()
    check("last sector is readable", has(s, "LBA131071:"), s[-300:])
finally:
    m.close()
data = open(HD, "rb").read()
check("the write really reached the image file (LBA 5000)", data[5000*512:5000*512+512] == bytes([165]) * 512)
check("neighbour sectors untouched", data[4999*512:4999*512+512] == bytes(512) and data[5001*512:5001*512+512] == bytes(512))
check("nothing else written", data[:5000*512] == bytes(5000*512))

# Installed mode (hard-disk boot, no CD): raw writes are refused. Use the plain dev disk image of the text build.
img = "lumaos-5.0-text.img"
m = Machine(img, "d86b", gui=False)
try:
    check("hd boot (text)", "Type 'help'" in m.wait_for("Type 'help'", timeout=90))
    time.sleep(1)
    m.line("run IDE3/System/Sys/disks.sw -w 7000 9 --force", 2.0); s = m.screen()
    check("hd boot: raw write refused (EPERM)", has(s, "writefailed", "errno1"), s[-300:])
    m.line("run IDE3/System/Sys/disks.sw -r 0", 1.5); s = m.screen()
    check("hd boot: raw read still works (boot sector 0x55aa)", has(s, "LBA0:", "55aa"), s[-300:])
finally:
    m.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
