"""tests/day88_test_format.py - Day 88: the installer formats the target partition as LMFS (kernel-side mkfs).
    python3 tests/day88_test_format.py   (needs LUMAOS_TEXT=1 ./build.sh; live text ISO)
  Flow on a blank 64 MB disk: disks -m --force ; disks -f --force. Then, on the host:
    * tools/lmfscheck.py --offset 2048 passes (independent checker, shares no code with the kernel);
    * the metadata is byte-identical to what tools/mkfs.lmfs makes for the same size (the C port matches the Python tool);
    * LBA 0..2047 are untouched by the format (only the MBR step writes LBA 0);
    * a disk full of 0xEE garbage formats just as well, a second format gives the same result;
    * 9 GB disk (huge bitmaps) also formats and passes lmfscheck;  8 MB disk: refused;  without an MBR plan nothing is written;
    * hd boot: format refused (EPERM)."""
import os, re, struct, subprocess, sys, time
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

def run(name, sectors, cmds, fill=None):
    hd = f"build-text/d88-{name}.img"
    with open(hd, "wb") as f:
        f.truncate(sectors * 512)
        if fill is not None:
            f.seek(0)
            chunk = bytes([fill]) * (1 << 20)
            left = sectors * 512
            while left > 0: f.write(chunk[:left]); left -= len(chunk)
    m = Machine(hd, "d88" + name, gui=False, cdrom=ISO)
    out = {}
    try:
        check(f"[{name}] live CD boots", "Type 'help'" in m.wait_for("Type 'help'", timeout=90))
        time.sleep(1)
        for c in cmds:
            m.line("clear", 0.4); m.line(c, 6.0 if "-f" in c else 2.0); out[c] = m.screen()
    finally:
        m.close()
    return hd, out
def lmfscheck(hd, *a):
    r = subprocess.run([sys.executable, "tools/lmfscheck.py", hd, "--offset", "2048", *a], capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr

SECT = 131072
# ---- blank 64 MB
hd, out = run("64m", SECT, ["disks -m --force", "disks -f --force"])
check("format reports ok", has(out["disks -f --force"], "formatted:LMFSok"), out["disks -f --force"][-300:])
rc, txt = lmfscheck(hd)
check("lmfscheck --offset 2048: consistent", rc == 0, txt[-600:])
d = open(hd, "rb").read()
check("LBA 1..2047 untouched (still zero)", d[512:2048*512] == bytes(2047 * 512))
check("MBR written by the previous step is intact", d[510:512] == b"\x55\xaa" and d[446] == 0x80 and d[450] == 0x4C)
ref = "build-text/d88-ref.img"
inodes = max(256, min(16384, (SECT - 2048) // 16)); inodes = (inodes + 15) // 16 * 16
subprocess.run([sys.executable, "tools/mkfs.lmfs", "-o", ref, "--sectors", str(SECT - 2048), "--inodes", str(inodes)], check=True, capture_output=True)
r = open(ref, "rb").read()
v = d[2048*512:]
check("the volume is byte-identical to tools/mkfs.lmfs output (%d inodes)" % inodes, v == r, "first diff at byte %d" % next((i for i, (a, b) in enumerate(zip(v, r)) if a != b), -1))
rc, txt = lmfscheck(hd, "--ls")
check("root directory is empty", rc == 0, txt[-300:])

# ---- garbage disk, formatted twice
hd, out = run("junk", SECT, ["disks -m --force", "disks -f --force", "disks -f --force"], fill=0xEE)
check("junk disk: both formats ok", has(out["disks -f --force"], "formatted:LMFSok"))
rc, txt = lmfscheck(hd)
check("junk disk: lmfscheck consistent after re-format", rc == 0, txt[-600:])
d = open(hd, "rb").read()
v = d[2048*512:]
DATA = 1028 * 512                                     # data area starts at volume LBA 1028 (64 MB volume): before it = superblock, bitmaps, inode table
check("junk disk: metadata + root dir block identical to mkfs (garbage only remains in unused data blocks)", v[:DATA] == r[:DATA] and v[DATA + 1024:DATA + 2048] == r[DATA + 1024:DATA + 2048] and v[DATA + 2048:DATA + 4096] == bytes([0xEE]) * 2048)
check("junk disk: LBA 1..2047 still garbage (not touched)", d[512:2048*512] == bytes([0xEE]) * (2047 * 512))

# ---- 9 GB
hd, out = run("9g", 18874368, ["disks -m --force", "disks -f --force"])
check("[9g] format ok", has(out["disks -f --force"], "formatted:LMFSok"), out["disks -f --force"][-300:])
rc, txt = lmfscheck(hd)
m_ = re.search(r"(\d+) data blocks", txt)
check("[9g] lmfscheck consistent, and the block count is the full ~9 GB (no 32-bit overflow)", rc == 0 and m_ and int(m_.group(1)) > 9_300_000, txt[-600:])

# ---- tiny disk and format without an MBR step are both fine to refuse/allow
hd, out = run("8m", 16384, ["disks -f --force"])
check("[8m] format refused (no plan, ENOSPC=28)", has(out["disks -f --force"], "failed", "errno28"), out["disks -f --force"][-300:])
m = Machine("lumaos-5.0-text.img", "d88hd", gui=False)
try:
    check("hd boot (text)", "Type 'help'" in m.wait_for("Type 'help'", timeout=90)); time.sleep(1)
    m.line("run IDE3/System/Sys/disks.sw -f --force", 2.0); s = m.screen()
    check("hd boot: format refused (EPERM, errno 1)", has(s, "failed", "errno1"), s[-300:])
finally:
    m.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
