"""tests/day90b_test_setupboot.py - Day 90b: GUI wizard installs ALL stages (plan/format/copy/boot-write); Finish restarts;
the disk then boots ALONE (no CD) into the GUI desktop. Needs ./build.sh and LUMAOS_TEXT=1 ./build.sh."""
import os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(__file__)); sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from PIL import Image
from day43_helpers import Machine, read_sym, read_int, uw_count, uw_ids, uw_field
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
src = open("tests/day82_test_demo.py").read()
exec(src[src.index("def move_to"):src.index("DOCK_TERM, DOCK_FILES")])
def grab(g, name):
    move_to(g, 760, 430); time.sleep(0.3)
    p = "build-text/d90b-%s.png" % name; g.png(p); return Image.open(p).convert("RGB")
def diff(a, b):
    box = (150, 40, 650, 340)
    return sum(1 for p, q in zip(a.crop(box).getdata(), b.crop(box).getdata()) if p != q)
os.makedirs("build-text", exist_ok=True)
SECT = 131072; HD = "build-text/d90b-disk.img"
with open(HD, "wb") as f: f.truncate(SECT * 512)
g = Machine(HD, "d90b", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso")
try:
    g.wait_for("Type 'help'", timeout=120); time.sleep(2)
    click(g, 20, 8, wait=0.8); click(g, 40, 59, wait=2.0)
    assert wait_count(g, 1)
    w = uw_ids(g)[0]; time.sleep(1.0)
    x0, y0, ww, hh = [uw_field(g, w, k) for k in ("x", "y", "w", "h")]
    cx, cy = x0 + 2, y0 + (hh - 330) - 2
    NEXT = (cx + 480 - 3 * 75 - 24 - 4 + 75 + 3 + 37, cy + 330 - 32 + 11)
    click(g, *NEXT, wait=1.0)
    click(g, cx + 134 + 6, cy + 36 + 12 * 11 + 20 + 6, wait=1.0)
    click(g, *NEXT, wait=1.0); click(g, *NEXT, wait=1.0)
    confirm = grab(g, "confirm")
    click(g, *NEXT, wait=0.4)
    prev, done = None, None
    for i in range(90):
        time.sleep(1.0); im = grab(g, "wait")
        if prev is not None and diff(im, prev) < 5 and diff(im, confirm) > 500 and i > 3: done = im; break
        prev = im
    check("the wizard reaches the Done page (all five stages)", done is not None)
    click(g, NEXT[0] + 75 + 12 + 3, NEXT[1], wait=0.5)          # Done page: the single Finish button sits in the right-most slot
    for _ in range(30):
        if g.proc.poll() is not None: break
        time.sleep(0.5)
    check("QEMU exited after Finish", g.proc.poll() is not None)
finally:
    g.close()
d = open(HD, "rb").read(512)
check("MBR signature 0x55AA at LBA 0", d[510:512] == b"\x55\xaa")
check("partition 1: Active, type 0x4C", d[446] == 0x80 and d[450] == 0x4C)
rc = subprocess.run([sys.executable, "tools/lmfscheck.py", HD, "--offset", "2048"], capture_output=True, text=True)
check("lmfscheck --offset 2048: consistent", rc.returncode == 0, rc.stdout + rc.stderr)
# boot the installed disk alone
g = Machine(HD, "d90b2", gui=True, elf="build/kernel.elf", vga="std", hd=True)
try:
    time.sleep(25)
    im = grab(g, "hdboot")
    cols = len(set(im.resize((160, 100)).getdata()))
    check("installed disk boots without CD into the GUI desktop (many colours on screen)", cols > 30, cols)
    lg = g.screen() if hasattr(g, "screen") else ""
finally:
    g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
