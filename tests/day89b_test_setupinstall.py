"""tests/day89b_test_setupinstall.py - Day 89b: the wizard really installs (stages plan -> format -> copy) from the GUI.
    python3 tests/day89b_test_setupinstall.py   (needs ./build.sh and LUMAOS_TEXT=1 ./build.sh; GUI ISO + blank 64 MB disk)
  Drives: logo menu -> Install LumaOS... -> Next, accept, Next, Next (Confirm) -> Install -> progress page -> Done page.
  Host side afterwards: the target volume (offset 2048) is consistent (lmfscheck) and identical to the source tree (all files byte-identical),
  and the extras exist. Cancelling in the middle of the copy leaves the disk without a bootable MBR (LBA 0 stays blank)."""
import mmap, os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(__file__)); sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from PIL import Image
from day43_helpers import Machine, read_sym, read_int, uw_count, uw_ids, uw_field
import lmfscheck
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
src = open("tests/day82_test_demo.py").read()
exec(src[src.index("def move_to"):src.index("DOCK_TERM, DOCK_FILES")])
def grab(g, name):
    move_to(g, 760, 430); time.sleep(0.3)
    p = "build-text/d89b-%s.png" % name; g.png(p); return Image.open(p).convert("RGB")
def diff(a, b):
    box = (150, 40, 650, 340)
    return sum(1 for p, q in zip(a.crop(box).getdata(), b.crop(box).getdata()) if p != q)
def tree(vol, ino=0, path=""):
    out = {}
    for name, i, _ in vol.dirents(vol.inode(ino)):
        if name in (".", ".."): continue
        n = vol.inode(i); p = path + "/" + name
        if n["type"] == 2: out[p] = None; out.update(tree(vol, i, p))
        else: out[p] = vol.read(n)
    return out
def load(img, off):
    f = open(img, "rb"); return lmfscheck.Volume(mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ), off)

def drive_to_confirm(g):
    click(g, 20, 8, wait=0.8); click(g, 40, 59, wait=2.0)
    assert wait_count(g, 1)
    w = uw_ids(g)[0]; time.sleep(1.0)
    x0, y0, ww, hh = [uw_field(g, w, k) for k in ("x", "y", "w", "h")]
    cx, cy = x0 + 2, y0 + (hh - 330) - 2
    NEXT = (cx + 480 - 3 * 75 - 24 - 4 + 75 + 3 + 37, cy + 330 - 32 + 11)
    CANCEL = (NEXT[0] + 75 + 12 + 3, NEXT[1])
    click(g, *NEXT, wait=1.0)
    click(g, cx + 134 + 6, cy + 36 + 12 * 11 + 20 + 6, wait=1.0)
    click(g, *NEXT, wait=1.0); click(g, *NEXT, wait=1.0)         # -> disk page -> confirm page
    return cx, cy, NEXT, CANCEL

os.makedirs("build-text", exist_ok=True)
SECT = 131072
HD = "build-text/d89b-disk.img"
with open(HD, "wb") as f: f.truncate(SECT * 512)
g = Machine(HD, "d89b", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso")
try:
    g.wait_for("Type 'help'", timeout=120); time.sleep(2)
    cx, cy, NEXT, CANCEL = drive_to_confirm(g)
    confirm = grab(g, "confirm")
    click(g, *NEXT, wait=0.4)                                     # Install
    shots = []
    for i in range(12):
        time.sleep(0.5); shots.append(grab(g, "run%d" % i))
    done = None
    for i in range(60):
        time.sleep(1.0)
        im = grab(g, "wait")
        if diff(im, shots[-1]) < 5 and diff(im, confirm) > 500 and i > 2: done = im; break
        shots.append(im)
    check("the progress page appears after Install", diff(shots[0], confirm) > 500)
    check("the screen changes while installing (progress is animated)", any(diff(a, b) > 20 for a, b in zip(shots, shots[1:])))
    done.save("build-text/d89b-done.png") if done else None
    check("the wizard reaches a stable final page", done is not None)
    # Done page has Finish (primary) only; Cancel is gone: the area where Cancel was is now plain background
    time.sleep(1.0)
finally:
    g.close()
rc = subprocess.run([sys.executable, "tools/lmfscheck.py", HD, "--offset", "2048"], capture_output=True, text=True)
check("lmfscheck --offset 2048: consistent", rc.returncode == 0, rc.stdout + rc.stderr)
srcv, dst = tree(load("build/sys-lmfs.img", 0)), tree(load(HD, 2048))
missing = [p for p in srcv if p not in dst]
bad = [p for p in srcv if p in dst and srcv[p] != dst[p]]
check("all %d source entries exist on the target" % len(srcv), not missing, missing[:5])
check("all files byte-identical", not bad, bad[:5])
check("extras: font, config, skeleton", {"/System/Fonts/sys8x8.fnt", "/System/Etc/lumaos.cfg", "/Administrator", "/User/User_1"} <= set(dst))
d = open(HD, "rb").read(2048 * 512)
check("nothing was written to LBA 0..2047 (MBR/boot area wait for Day 90)", d == bytes(len(d)))

# ---- cancel in the middle: nothing bootable is left
HD2 = "build-text/d89b-cancel.img"
with open(HD2, "wb") as f: f.truncate(SECT * 512)
g = Machine(HD2, "d89c", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso")
try:
    g.wait_for("Type 'help'", timeout=120); time.sleep(2)
    cx, cy, NEXT, CANCEL = drive_to_confirm(g)
    click(g, *NEXT, wait=0.0)                                     # Install
    g.send("sendkey esc", 0.1)                                    # Esc = Cancel while installing (keys are faster than moving the mouse)
    shot = grab(g, "cancel-dialog")
    g.send("sendkey y", 0.3)                                      # Yes
    check("Cancel + Yes while installing closes Setup", wait_count(g, 0))
finally:
    g.close()
d = open(HD2, "rb").read(2048 * 512)
check("after a cancelled install LBA 0..2047 are still blank (disk not bootable)", d == bytes(len(d)))
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
