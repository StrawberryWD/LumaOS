"""tests/day86b_test_setupgui.py - Day 86b: the Setup wizard (setup.sw) pages: Welcome -> License -> Disk -> Confirm
    python3 tests/day86b_test_setupgui.py   (needs ./build.sh; GUI ISO + blank 64 MB disk, QEMU std)
  Launched from the logo menu ("Install LumaOS..." exists only in Live mode), driven with the mouse and keyboard.
  Checks use the window state (uw_* helpers) and screenshots (distinct pages; Next disabled until the licence is accepted;
  the disk page shows the QEMU disk; Cancel asks for confirmation; Esc / No keeps the wizard; Yes closes it)."""
import os, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from PIL import Image
from day43_helpers import Machine, read_sym, read_int, uw_count, uw_ids, uw_field, uw_top
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
src = open("tests/day82_test_demo.py").read()
exec(src[src.index("def move_to"):src.index("DOCK_TERM, DOCK_FILES")])
os.makedirs("build-text", exist_ok=True)
HD = "build-text/d86b-blank.img"
with open(HD, "wb") as f: f.truncate(131072 * 512)
def grab(g, name):
    move_to(g, 760, 430); time.sleep(0.3)             # park the mouse outside the window so the cursor never shows up in comparisons
    p = "build-text/d86b-%s.png" % name; g.png(p); return Image.open(p).convert("RGB")
def diff(a, b):
    # ignore the bottom button strip (mouse cursor / hover) of the wizard window
    box = (150, 40, 650, 340)
    return sum(1 for p, q in zip(a.crop(box).getdata(), b.crop(box).getdata()) if p != q)
# client-area coordinates -> screen (setup.sw is 480x330)
def cl(g, w): return uw_field(g, w, "x"), uw_field(g, w, "y") + 24   # title bar height of a user window (see window1.c)

g = Machine(HD, "d86b", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso")
try:
    g.wait_for("Type 'help'", timeout=120); time.sleep(2)
    base = grab(g, "desktop")
    click(g, 20, 8, wait=0.8)                       # logo menu
    open_menu = grab(g, "menu")
    check("logo menu opens", sum(p != q for p, q in zip(base.crop((0, 20, 200, 130)).getdata(),           # the menu is top-left,
                                                        open_menu.crop((0, 20, 200, 130)).getdata())) > 300)   # outside diff()'s box
    click(g, 40, 8 + 15 * 3 + 6, wait=2.0)            # 3rd item: Install LumaOS...
    check("Setup opens as a user window", wait_count(g, 1))
    w = uw_ids(g)[0]
    time.sleep(1.0)
    x0, y0 = uw_field(g, w, "x"), uw_field(g, w, "y")
    ww, hh = uw_field(g, w, "w"), uw_field(g, w, "h")
    print("window", x0, y0, ww, hh)
    p1 = grab(g, "p1-welcome")
    # find the Next button by scanning: buttons sit at the bottom right of the client area
    cx, cy = x0 + (ww - 480) // 2, y0 + hh - 330 - 2     # best guess; refined below
    # client origin: window x, y + title bar (24) ; use the real client size
    cx, cy = x0 + 2, y0 + (hh - 330) - 2
    NEXT = (cx + 480 - 3 * 75 - 24 - 4 + 75 + 3 + 37, cy + 330 - 32 + 11)
    BACK = (NEXT[0] - 78, NEXT[1])
    CANCEL = (NEXT[0] + 75 + 12 + 3, NEXT[1])
    click(g, *NEXT, wait=1.0)
    p2 = grab(g, "p2-license")
    check("Next -> License page (screen changes)", diff(p1, p2) > 500)
    click(g, *NEXT, wait=1.0)
    p2b = grab(g, "p2-license-still")
    check("Next is disabled until the licence is accepted", diff(p2, p2b) < 20)
    # tick the checkbox (client 134+6, 36+12*11+20+6)
    click(g, cx + 134 + 6, cy + 36 + 12 * 11 + 20 + 6, wait=1.0)
    p2c = grab(g, "p2-license-accepted")
    check("ticking 'I accept' changes the page", diff(p2, p2c) > 20)
    # the whole row (box + text) is clickable and one click = exactly one toggle (no flicker / double toggle)
    LBL = (cx + 134 + 150, cy + 36 + 12 * 11 + 20 + 6)
    click(g, *LBL, wait=1.0)
    check("clicking the label un-ticks it (once)", diff(grab(g, "p2-unticked"), p2) < 20)
    click(g, *LBL, wait=1.0)
    check("clicking the label ticks it again (once)", diff(grab(g, "p2-reticked"), p2c) < 20)
    time.sleep(1.0)
    check("the state is stable (no flicker): two frames 1 s apart are identical", diff(grab(g, "p2-s1"), grab(g, "p2-s2")) < 5)
    click(g, *NEXT, wait=1.0)
    p3 = grab(g, "p3-disk")
    check("Next -> Select disk page", diff(p2c, p3) > 500)
    # the disk list shows a blue selected row (the QEMU disk): look for blue (0,0,170)-ish pixels inside the list box
    box = p3.crop((cx + 134, cy + 62, cx + 134 + 330, cy + 62 + 20))
    blues = sum(1 for (r, gg, b) in box.getdata() if b > 180 and r < 60 and 80 < gg < 150)
    check("disk page: the disk row is highlighted", blues > 500, blues)
    click(g, *NEXT, wait=1.0)
    p4 = grab(g, "p4-confirm")
    check("Next -> Confirm page", diff(p3, p4) > 500)
    click(g, *BACK, wait=1.0)
    check("Back returns to the Disk page", diff(grab(g, "p3b"), p3) < 20)
    click(g, *BACK, wait=1.0); click(g, *BACK, wait=1.0)
    check("Back x2 returns to the Welcome page", diff(grab(g, "p1b"), p1) < 20)
    # Cancel -> confirmation; No keeps the wizard
    click(g, *CANCEL, wait=1.0)
    pc = grab(g, "cancel")
    check("Cancel asks for confirmation", diff(pc, p1) > 300)
    g.send("sendkey esc", 0.2); time.sleep(1.0)      # raw key: g.key() would lazily open a Terminal with Ctrl+T first
    check("Esc answers No: back on the Welcome page", diff(grab(g, "after-esc"), p1) < 20 and uw_count(g) == 1)
    click(g, *CANCEL, wait=1.0)
    click(g, cx + 240 - 81 + 37, cy + 178 + 11, wait=1.0)      # Yes
    check("Yes exits Setup (window closes)", wait_count(g, 0))
finally:
    g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
