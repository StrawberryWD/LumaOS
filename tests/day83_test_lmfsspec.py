"""tests/day83_test_lmfsspec.py - Day 83: doc/lmfs-spec.md is the format that mkfs.lmfs, the kernel and ISO really use
    python3 tests/day83_test_lmfsspec.py   (needs ./build.sh)
  tools/lmfscheck.py is written from the spec alone (no kernel / mkfs code). It must call consistent:
   a) fresh mkfs.lmfs images of several sizes / inode counts, with a file that needs the indirect block;
   b) the system volume shipped in lumaos-5.0.iso (BOOT/LMFS.IMG), byte for byte;
   c) the IDE3 volume of a hard-disk image after the KERNEL did mkdir / create / cp (small+large) / rename / rm / rmdir
      in QEMU (this is the spec <-> kernel-driver check);
  and it must catch damage: flipped bitmap bit, bad magic, duplicated block pointer, wrong '..'.
  Also: the spec names every field, constant and rule it is supposed to (sizes asserted against the headers).
"""
import os, re, shutil, struct, subprocess, sys, time, tempfile
sys.path.insert(0, os.path.dirname(__file__)); sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from day43_helpers import Machine
import lmfscheck
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
def squash(s): return re.sub(r"\s+", "", s)
def has(s, *words): q = squash(s); return all(squash(w) in q for w in words)
tmp = tempfile.mkdtemp(prefix="d83")

# ---- spec text vs headers
spec = open("doc/lmfs-spec.md").read()
hdr = open("kernel/fs/lmfs/lmfs.h").read()
def hdef(name): return re.search(r"#define\s+%s\s+(\d+)" % name, hdr).group(1)
for sym, shown in (("LMFS_BLOCK_SIZE", "1024"), ("LMFS_INODE_SIZE", "64"), ("LMFS_DIRENT_SIZE", "64"), ("LMFS_NAME_MAX", "55")):
    check("spec states %s = %s (matches lmfs.h)" % (sym, shown), hdef(sym) == shown and sym in spec and shown in spec)
check("spec has the magic 0x4C4D4653", "0x4C4D4653" in spec and "0x4C4D4653" in hdr.upper().replace("0X", "0x").replace("U", "") or "4C4D4653" in spec)
for w in ("superblock", "inode bitmap", "data bitmap", "inode table", "data area", "direct", "indirect1", "feature_incompat",
          "block 0", "inode 0", "mount", "Limits", "Compatibility"):
    check("spec covers: " + w, w.lower() in spec.lower())

# ---- a) mkfs images
big = os.path.join(tmp, "big.bin"); open(big, "wb").write(bytes(range(256)) * 120)           # 30720 B = 30 blocks -> needs indirect1
for name, args in (("default", []), ("small", ["--sectors", "400", "--inodes", "32"]), ("large", ["--sectors", "20000", "--inodes", "1024"])):
    img = os.path.join(tmp, name + ".img")
    r = subprocess.run(["python3", "tools/mkfs.lmfs", "-o", img, "--add", big + ":big.bin"] + args, capture_output=True, text=True)
    if r.returncode: check("mkfs " + name, False, r.stdout[-300:] + r.stderr[-300:]); continue
    v = lmfscheck.Volume(open(img, "rb").read())
    errs, st = lmfscheck.check(v)
    check("[mkfs %s] consistent per the spec (%s)" % (name, st), not errs, errs)
    n = v.lookup("/big.bin")
    ok = n is not None and v.read(v.inode(n)) == open(big, "rb").read() and v.inode(n)["ind1"] != 0
    check("[mkfs %s] big.bin read back through direct+indirect1" % name, ok)

# ---- b) the volume inside the ISO
iso = open("lumaos-5.0.iso", "rb").read(); sysimg = open("build/sys-lmfs.img", "rb").read()
check("lumaos-5.0.iso contains build/sys-lmfs.img byte for byte (BOOT/LMFS.IMG)", sysimg in iso)
errs, st = lmfscheck.check(lmfscheck.Volume(sysimg))
check("[ISO system volume] consistent per the spec (%s)" % st, not errs, errs[:5])
v = lmfscheck.Volume(sysimg)
check("[ISO system volume] has System/Sys/ls.sw and Public/Doc/welcome.txt", v.lookup("/System/Sys/ls.sw") and v.lookup("/Public/Doc/welcome.txt"))

# ---- damage is detected
good = bytearray(sysimg)
def damaged(f):
    b = bytearray(good); f(b); return lmfscheck.check(lmfscheck.Volume(bytes(b)))[0]
vol = lmfscheck.Volume(sysimg)
check("damage: flipped data-bitmap bit detected", damaged(lambda b: b.__setitem__(vol.db_lba * 512 + 100, b[vol.db_lba * 512 + 100] ^ 0x10)))
check("damage: cleared inode-bitmap bit detected", damaged(lambda b: b.__setitem__(vol.ib_lba * 512, b[vol.ib_lba * 512] & ~0x02)))
def dup_ptr(b):
    o = vol.it_lba * 512 + 64 * vol.lookup("/Public/App/hello.sw") + 12
    p = vol.it_lba * 512 + 64 * vol.lookup("/Public/Doc/welcome.txt") + 12
    b[o:o + 4] = b[p:p + 4]
check("damage: two files sharing a block detected", damaged(dup_ptr))
def bad_dotdot(b):
    n = vol.lookup("/Public"); blk = (vol.data_lba + vol.inode(n)["direct"][0] * 2) * 512
    b[blk + 64:blk + 68] = struct.pack("<I", 5)
check("damage: wrong '..' detected", damaged(bad_dotdot))
try:
    lmfscheck.Volume(bytes(b"\0" * 8192)); check("damage: bad magic rejected", False)
except ValueError: check("damage: bad magic rejected", True)

# ---- c) kernel-written volume
for vga in ("std",):
    img = "build-text/test-d83.img"; shutil.copyfile("lumaos-5.0.img", img)
    g = Machine(img, "d83", gui=True, elf="build/kernel.elf", vga=vga)
    try:
        g.wait_for("Type 'help'", timeout=120); time.sleep(2)
        for cmd in ("mkdir IDE3/d1", "mkdir IDE3/d1/sub", "create IDE3/d1/a.txt", "cp IDE3/System/SysApp/explorer.sw IDE3/d1/big.sw",
                    "cp IDE3/System/Sys/ls.sw IDE3/d1/sub/ls.sw", "rename IDE3/d1/a.txt IDE3/d1/b.txt", "create IDE3/gone.txt", "rm IDE3/gone.txt",
                    "mkdir IDE3/empty", "rmdir IDE3/empty"):
            g.line(cmd, 2.0)
        g.line("clear", 0.4); g.line("ls IDE3/d1", 2.0)
        check("kernel session: d1 has b.txt, big.sw, sub/", has(g.gui_screen(), "b.txt", "big.sw", "sub/"), g.gui_screen()[-300:])
        time.sleep(1.0)
    finally:
        g.close()
    data = open(img, "rb").read()
    v = lmfscheck.Volume(data, 100000)
    errs, st = lmfscheck.check(v)
    check("[disk IDE3 after kernel changes] consistent per the spec (%s)" % st, not errs, errs[:8])
    n = v.lookup("/d1/big.sw")
    src = lmfscheck.Volume(data, 100000)
    orig = src.lookup("/System/SysApp/explorer.sw")
    check("[disk IDE3] big.sw (needs indirect1) is identical to explorer.sw", n and orig and v.read(v.inode(n)) == v.read(v.inode(orig)) and v.inode(n)["ind1"] != 0)
    check("[disk IDE3] rename/rm/rmdir effects: b.txt there; a.txt, gone.txt, empty/ gone",
          v.lookup("/d1/b.txt") is not None and not v.lookup("/d1/a.txt") and not v.lookup("/gone.txt") and not v.lookup("/empty"))
shutil.rmtree(tmp, ignore_errors=True)
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
