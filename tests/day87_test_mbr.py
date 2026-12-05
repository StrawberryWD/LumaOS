"""tests/day87_test_mbr.py - Day 87: the installer writes a real MBR: LumaOS boot code + partition table (type 0x4C, Active, start 2048)
    python3 tests/day87_test_mbr.py   (needs LUMAOS_TEXT=1 ./build.sh; live text ISO)
  64 MB disk : `disks -p` = {2048, 129024}; `disks -m --force` writes LBA 0; the disk image then has the boot code of boot/mbr.asm in
               bytes 0..445, one entry {0x80, type 0x4C, start 2048, count 129024, sane CHS}, 3 empty entries, 0x55AA;
               `disks` shows the partition; nothing else on the disk changed; sfdisk (if installed) agrees.
  9 GB disk  : the end CHS is clamped to FE FF FF.   8 MB disk: no plan (ENOSPC = errno 28), MBR untouched.
  hd boot    : SETUP_OP refused (EPERM)."""
import os, re, struct, subprocess, sys, time, shutil
sys.path.insert(0, os.path.dirname(__file__))
from day43_helpers import Machine
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
def has(s, *w): q = re.sub(r"\s+", "", s); return all(re.sub(r"\s+", "", x) in q for x in w)
ISO = "lumaos-5.0-text.iso"
os.makedirs("build-text", exist_ok=True)
mbr_bin = open("build-text/mbr.bin", "rb").read() if os.path.exists("build-text/mbr.bin") else open("build/mbr.bin", "rb").read()
check("mbr.bin is one sector with the 0x55AA signature", len(mbr_bin) == 512 and mbr_bin[510:] == b"\x55\xaa")
check("boot code fits below the partition table (bytes 446..509 are zero in mbr.bin)", mbr_bin[446:510] == bytes(64))

def run(name, sectors, cmds, prefill=None):
    hd = f"build-text/d87-{name}.img"
    with open(hd, "wb") as f:
        f.truncate(sectors * 512)
        if prefill:
            for lba, data in prefill: f.seek(lba * 512); f.write(data)
    m = Machine(hd, "d87" + name, gui=False, cdrom=ISO)
    out = {}
    try:
        check(f"[{name}] live CD boots", "Type 'help'" in m.wait_for("Type 'help'", timeout=90))
        time.sleep(1)
        for c in cmds:
            m.line("clear", 0.4); m.line(c, 2.0); out[c] = m.screen()
    finally:
        m.close()
    return hd, out

# ---- 64 MB
SECT = 131072
junk = bytes([0xEE]) * 512
hd, out = run("64m", SECT, ["disks -p", "disks -m --force", "disks"], prefill=[(0, junk), (1, junk), (2047, junk), (2048, junk)])
check("plan = start 2048, size 129024 (63 MB)", has(out["disks -p"], "start2048", "size129024"), out["disks -p"][-300:])
check("disks -m --force reports MBR written", has(out["disks -m --force"], "MBRwritten"), out["disks -m --force"][-300:])
check("disks lists part 1: type 0x4c start 2048 active", has(out["disks"], "part1:", "type0x4c", "start2048", "size129024", "active"), out["disks"][-300:])
d = open(hd, "rb").read()
s0 = d[:512]
check("LBA 0: boot code == mbr.bin[0:446]", s0[:446] == mbr_bin[:446])
e = s0[446:462]
status, c0, typ, ce, start, cnt = struct.unpack("<B3sB3sII", e)
check("entry 1: Active, type 0x4C, start 2048, count 129024", status == 0x80 and typ == 0x4C and start == 2048 and cnt == SECT - 2048, (status, typ, start, cnt))
# CHS start of LBA 2048 with 255/63: cyl 0, head 32, sector 33
check("entry 1: start CHS = (0, 32, 33)", tuple(c0) == (32, 33, 0), tuple(c0))
lastlba = 2048 + cnt - 1                       # 131071 -> cyl 8, head 0? computed independently
cyl, r = divmod(lastlba, 255 * 63); head, sec = divmod(r, 63)
check("entry 1: end CHS matches LBA %d" % lastlba, tuple(ce) == (head, (sec + 1) | ((cyl >> 2) & 0xC0), cyl & 0xFF), tuple(ce))
check("entries 2..4 empty, signature 0x55AA", s0[462:510] == bytes(48) and s0[510:] == b"\x55\xaa")
check("LBA 1, 2047, 2048 untouched (the installer only writes LBA 0 here)", d[512:1024] == junk and d[2047*512:2048*512] == junk and d[2048*512:2049*512] == junk)
check("the rest of the disk is still zero", d[2049*512:] == bytes(len(d) - 2049 * 512))
if shutil.which("sfdisk"):
    r = subprocess.run(["sfdisk", "-d", hd], capture_output=True, text=True)
    check("sfdisk agrees: start=2048, type=4c, bootable", has(r.stdout, "start=2048", "type=4c", "bootable"), r.stdout + r.stderr)

# ---- 2 GB: CHS clamp
hd, out = run("9g", 18874368, ["disks -m --force"])
s0 = open(hd, "rb").read(512)
check("[9g] MBR written", has(out["disks -m --force"], "MBRwritten"))
check("[9g] end CHS clamped to FE FF FF", s0[446 + 5:446 + 8] == b"\xfe\xff\xff", s0[451:454].hex())
check("[9g] count = total - 2048", struct.unpack("<I", s0[446 + 12:446 + 16])[0] == 18874368 - 2048)

# ---- tiny disk
hd, out = run("8m", 16384, ["disks -p", "disks -m --force"], prefill=[(0, junk)])
check("[8m] no plan: ENOSPC (errno 28)", has(out["disks -p"], "noplan", "errno28"), out["disks -p"][-300:])
check("[8m] write MBR refused, LBA 0 untouched", has(out["disks -m --force"], "failed") and open(hd, "rb").read(512) == junk)

# ---- hd boot: refused
m = Machine("lumaos-5.0-text.img", "d87hd", gui=False)
try:
    check("hd boot (text)", "Type 'help'" in m.wait_for("Type 'help'", timeout=90)); time.sleep(1)
    m.line("run IDE3/System/Sys/disks.sw -m --force", 2.0); s = m.screen()
    check("hd boot: write MBR refused (EPERM, errno 1)", has(s, "failed", "errno1"), s[-300:])
finally:
    m.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
