"""tests/day90_test_bootwrite.py - Day 90: boot write, then boot the installed disk ALONE (no CD) in QEMU.
    python3 tests/day90_test_bootwrite.py   (needs LUMAOS_TEXT=1 ./build.sh; live text ISO)
  Phase 1 (live CD + blank 64 MB disk): disks -b before copy is refused (EINVAL 22); disks -f ; disks -c ; disks -b.
     Host side: kernel.bin at LBA 6.. byte-identical to the ISO's kernel (zero padded to a sector), loader at LBA 1..4, record "LINST1" at LBA 1030
     (partition start/size, kernel size, checksum), MBR = boot code + active 0x4C partition, volume consistent; the MBR was written LAST
     (a failure before it leaves LBA 0 blank - covered by the GUI cancel test of day89b).
  Phase 2 (same disk, NO CD): the BIOS boots MBR -> loader -> kernel from the hard disk; the kernel finds the installed system, mounts HD0,
     loads font and config from it, skips the fixture self-tests, and the shell works: ls, cat System/Etc/lumaos.cfg, run a program, write a file
     (and the volume is still consistent afterwards: nothing overwrote it).
  Phase 3: hd boot: disks -b refused (EPERM)."""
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
SECT = 131072
HD = "build-text/d90-disk.img"
with open(HD, "wb") as f: f.truncate(SECT * 512)

m = Machine(HD, "d90a", gui=False, cdrom=ISO)
out = {}
try:
    check("live CD boots", "Type 'help'" in m.wait_for("Type 'help'", timeout=90)); time.sleep(1)
    for c, t in [("disks -b --force", 2.0), ("disks -f --force", 6.0), ("disks -b --force", 2.0), ("disks -c --force", 12.0), ("disks -b --force", 8.0)]:
        m.line("clear", 0.4); m.line(c, t); out.setdefault(c, []).append(m.screen())
finally:
    m.close()
check("boot write before format/copy is refused (ENODEV 19)", has(out["disks -b --force"][0], "bootwritefailed", "errno19"), out["disks -b --force"][0][-300:])
check("boot write after format but before copy is refused (EINVAL 22)", has(out["disks -b --force"][1], "bootwritefailed", "errno22"), out["disks -b --force"][1][-300:])
check("boot write after copy succeeds", has(out["disks -b --force"][2], "bootwritten"), out["disks -b --force"][2][-300:])

d = open(HD, "rb").read(1100 * 512)
kern = open("build-text/kernel.bin", "rb").read()
pad = (len(kern) + 511) // 512 * 512
check("kernel at LBA 6.. is byte-identical to kernel.bin (%d bytes)" % len(kern), d[6*512:6*512+len(kern)] == kern and d[6*512+len(kern):6*512+pad] == bytes(pad - len(kern)))
ldr = open("build-text/loader.bin", "rb").read()
check("loader at LBA 1..4 == loader.bin", d[512:512+len(ldr)] == ldr)
rec = d[1030*512:1031*512]
check("install record 'LINST1' at LBA 1030", rec[:6] == b"LINST1")
start, size, ksz, csum = struct.unpack_from("<IIII", rec, 12)
h = 0
for b in kern: h = (h * 31 + b) & 0xFFFFFFFF
check("record: partition 2048/%d, kernel size, checksum" % (SECT - 2048), (start, size, ksz, csum) == (2048, SECT - 2048, len(kern), h), (start, size, ksz, csum, h))
mbr = open("build-text/mbr.bin", "rb").read()
check("MBR: boot code + active 0x4C partition at 2048", d[:446] == mbr[:446] and d[446] == 0x80 and d[450] == 0x4C and d[510:512] == b"\x55\xaa")
rc = subprocess.run([sys.executable, "tools/lmfscheck.py", HD, "--offset", "2048"], capture_output=True, text=True)
check("lmfscheck --offset 2048: consistent", rc.returncode == 0, rc.stdout + rc.stderr)

# ---------------- phase 2: boot the installed disk alone
m = Machine(HD, "d90b", gui=False)                                     # no cdrom
try:
    scr = m.wait_for("Type 'help'", timeout=120)
    check("installed disk boots by itself (no CD) to the shell", "Type 'help'" in scr, scr[-600:])
    check("kernel reports the installed system / HD0", has(scr, "installedLumaOSfound") and has(scr, "mountedasHD0"), scr[-1500:])
    check("font and config were loaded from HD0", has(scr, "HD0/System/Fonts/sys8x8.fnt") and has(scr, "HD0/System/Etc/lumaos.cfg"), scr[-1500:])
    check("fixture self-tests were skipped (no IDE driver test banner)", "IDE driver test" not in scr)
    time.sleep(1)
    m.line("ls", 2.0); s = m.screen()
    check("ls shows the installed tree (System, Public, Administrator, User)", has(s, "System", "Public", "Administrator", "User"), s[-500:])
    m.line("clear", 0.4); m.line("cat System/Etc/lumaos.cfg", 2.0); s = m.screen()
    check("cat System/Etc/lumaos.cfg works", "theme" in s.lower() or "dock" in s.lower() or "resolution" in s.lower() or "width" in s.lower(), s[-500:])
    m.line("clear", 0.4); m.line("echo hello from the installed disk", 1.5); s = m.screen()
    check("a program from System/Sys runs (echo)", has(s, "hellofromtheinstalleddisk"), s[-300:])
    m.line("clear", 0.4); m.line("echo installedandwritable > note.txt", 2.0); m.line("clear", 0.3); m.line("cat note.txt", 1.5); s = m.screen()
    check("the installed volume is writable", has(s, "installedandwritable"), s[-300:])
    m.line("clear", 0.4); m.line("run System/Sys/disks.sw -b --force", 2.0); s = m.screen()
    check("installed mode: boot write refused (EPERM, errno 1)", has(s, "bootwritefailed", "errno1"), s[-300:])
finally:
    m.close()
rc = subprocess.run([sys.executable, "tools/lmfscheck.py", HD, "--offset", "2048", "--ls"], capture_output=True, text=True)
check("after the first boot the volume is still consistent and has note.txt", rc.returncode == 0 and "note.txt" in rc.stdout, rc.stdout[-500:] + rc.stderr)
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
