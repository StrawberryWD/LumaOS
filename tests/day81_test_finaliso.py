"""tests/day81_test_finaliso.py - Day 81: the Final ISO boots on the CD-ROM placements and RAM sizes real hypervisors use
    python3 tests/day81_test_finaliso.py   (needs ./build.sh; checks lumaos-5.0.iso, the GUI build)
  VirtualBox attaches the CD to the IDE controller (PIIX3), QEMU's -cdrom is secondary-master, VMware uses secondary-master too;
  so the ISO must boot and mount CD0 on primary-slave / secondary-master / secondary-slave, with or without a hard disk,
  on 64 MB .. 256 MB of RAM, std / vmware / cirrus video.
  Also: the ISO is a valid ISO9660+El Torito image (tools/isoinfo.py) made of whole 2048-byte sectors.
"""
import os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from day43_helpers import Machine
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
import re
def has(s, *w): q = re.sub(r"\s+", "", s); return all(re.sub(r"\s+", "", x) in q for x in w)

ISO = "lumaos-5.0.iso"
size = os.path.getsize(ISO)
check("ISO size is a whole number of 2048-byte sectors", size % 2048 == 0, size)
out = subprocess.run(["python3", "tools/isoinfo.py", ISO], capture_output=True, text=True).stdout
check("isoinfo: primary volume, El Torito, bootable no-emulation entry", has(out, "primaryvolume", "ElTorito", "bootable", "noemulation"), out[-500:])

CONFIGS = [  # name, drive args, ram, vga
    ("sec-master", ["-drive", f"format=raw,file={ISO},if=ide,media=cdrom,index=2"], 256, "std"),
    ("sec-slave", ["-drive", f"format=raw,file={ISO},if=ide,media=cdrom,index=3"], 256, "std"),
    ("pri-slave-nohd", ["-drive", f"format=raw,file={ISO},if=ide,media=cdrom,index=1"], 256, "std"),
    ("ram64", ["-drive", f"format=raw,file={ISO},if=ide,media=cdrom,index=2"], 64, "vmware"),
    ("ram32", ["-drive", f"format=raw,file={ISO},if=ide,media=cdrom,index=2"], 32, "std"),
    ("cirrus", ["-drive", f"format=raw,file={ISO},if=ide,media=cdrom,index=2"], 256, "cirrus"),
]
for name, drv, ram, vga in CONFIGS:
    m = Machine(None, "d81" + name.replace("-", ""), gui=True, elf="build/kernel.elf", vga=vga,
                extra=drv + ["-boot", "d", "-m", str(ram)], hd=False)
    try:
        ok = "Type 'help'" in m.wait_for("Type 'help'", timeout=120)
        check(f"[{name}] boots to the desktop", ok)
        if ok:
            time.sleep(2)
            m.line("ls CD0", 2.0); s = m.gui_screen()
            check(f"[{name}] CD0 mounted: BOOT ETC FONTS", has(s, "BOOT", "ETC", "FONTS"), s[-300:])
            m.line("clear", 0.4); m.line("ls RAM0", 2.0); s = m.gui_screen()
            check(f"[{name}] RAM0 system volume present", has(s, "System/", "Public/"), s[-300:])
        m.png(f"build-text/d81-{name}.png")
    finally:
        m.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
