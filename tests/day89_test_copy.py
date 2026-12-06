"""tests/day89_test_copy.py - Day 89: the copy engine (install.c): ISO's system tree + font/config -> the formatted target volume, verified.
    python3 tests/day89_test_copy.py   (needs LUMAOS_TEXT=1 ./build.sh; live text ISO)
  64 MB blank disk:  disks -m --force ; disks -f --force ; disks -c --force
  Host side: the target volume (offset 2048) is compared with the source image (build-text/sys-lmfs.img) file by file
  (path, size, content), plus the extras (System/Fonts/sys8x8.fnt == the font on the ISO, System/Etc/lumaos.cfg, the directory skeleton);
  tools/lmfscheck.py says the volume is consistent;  LBA 0..2047 other than the MBR are untouched.
  Negative: copy before format fails (ENODEV 19); copy a second time without re-formatting fails cleanly (EEXIST-like ENOSPC) and
  re-format + copy works again; hd boot: copy refused (EPERM)."""
import mmap, os, re, subprocess, sys, time
sys.path.insert(0, os.path.dirname(__file__)); sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from day43_helpers import Machine
import lmfscheck
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
def has(s, *w): q = re.sub(r"\s+", "", s); return all(re.sub(r"\s+", "", x) in q for x in w)
ISO = "lumaos-5.0-text.iso"
SRC = "build-text/sys-lmfs.img"
os.makedirs("build-text", exist_ok=True)

def tree(vol, ino=0, path=""):
    out = {}
    for name, i, _ in vol.dirents(vol.inode(ino)):
        if name in (".", ".."): continue
        n = vol.inode(i)
        p = path + "/" + name
        if n["type"] == 2:
            out[p] = None
            out.update(tree(vol, i, p))
        else:
            out[p] = vol.read(n)
    return out
def load(img, off):
    f = open(img, "rb")
    return lmfscheck.Volume(mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ), off)

def run(name, sectors, cmds):
    hd = f"build-text/d89-{name}.img"
    with open(hd, "wb") as f: f.truncate(sectors * 512)
    m = Machine(hd, "d89" + name, gui=False, cdrom=ISO)
    out = {}
    try:
        check(f"[{name}] live CD boots", "Type 'help'" in m.wait_for("Type 'help'", timeout=90))
        time.sleep(1)
        for c in cmds:
            m.line("clear", 0.4); m.line(c, 12.0 if " -c" in c else (6.0 if " -f" in c else 2.0)); out.setdefault(c, []).append(m.screen())
    finally:
        m.close()
    return hd, out

SECT = 131072
hd, out = run("64m", SECT, ["disks -c --force", "disks -m --force", "disks -f --force", "disks -c --force", "disks -c --force", "disks -f --force", "disks -c --force"])
check("copy before format fails (ENODEV 19)", has(out["disks -c --force"][0], "failedtostart", "errno19"), out["disks -c --force"][0][-300:])
check("copy after format: 'copied N items ... verified'", has(out["disks -c --force"][1], "copied", "verified"), out["disks -c --force"][1][-400:])
check("second copy without re-format fails cleanly (no crash)", has(out["disks -c --force"][2], "FAILED") or has(out["disks -c --force"][2], "failedtostart"), out["disks -c --force"][2][-300:])
check("re-format + copy works again", has(out["disks -c --force"][3], "copied", "verified"), out["disks -c --force"][3][-400:])

rc = subprocess.run([sys.executable, "tools/lmfscheck.py", hd, "--offset", "2048"], capture_output=True, text=True)
check("lmfscheck --offset 2048: consistent", rc.returncode == 0, rc.stdout + rc.stderr)
src, dst = tree(load(SRC, 0)), tree(load(hd, 2048))
n_files = sum(1 for v in src.values() if v is not None)
check("source tree has files (%d files, %d entries)" % (n_files, len(src)), n_files >= 20)
missing = [p for p in src if p not in dst]
check("every source entry exists on the target", not missing, missing[:5])
bad = [p for p in src if p in dst and src[p] != dst[p]]
check("every file is byte-identical to the source", not bad, bad[:5])
extra = sorted(set(dst) - set(src))
print("extras on target:", extra)
check("extras = font, config and the directory skeleton", set(extra) >= {"/System/Fonts", "/System/Fonts/sys8x8.fnt", "/System/Etc", "/System/Etc/lumaos.cfg", "/Administrator", "/User", "/User/User_1"}, extra)
font = open("build-text/sys8x8.fnt", "rb").read()
check("System/Fonts/sys8x8.fnt == the font on the ISO", dst.get("/System/Fonts/sys8x8.fnt") == font)
check("System/Etc/lumaos.cfg == resources/LUMAOS.CFG", dst.get("/System/Etc/lumaos.cfg") == open("resources/LUMAOS.CFG", "rb").read())
check("System/SysApp/setup.sw and System/Sys/disks.sw were copied", "/System/SysApp/setup.sw" in dst and "/System/Sys/disks.sw" in dst)
d = open(hd, "rb").read(2048 * 512)
check("LBA 1..2047 untouched, MBR intact", d[512:] == bytes(len(d) - 512) and d[510:512] == b"\x55\xaa" and d[450] == 0x4C)

m = Machine("lumaos-5.0-text.img", "d89hd", gui=False)
try:
    check("hd boot (text)", "Type 'help'" in m.wait_for("Type 'help'", timeout=90)); time.sleep(1)
    m.line("run IDE3/System/Sys/disks.sw -c --force", 2.0); s = m.screen()
    check("hd boot: copy refused (EPERM, errno 1)", has(s, "failedtostart", "errno1"), s[-300:])
finally:
    m.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
