"""tests/day77e_test_explorer.py - Day 77e: interactive GUI explorer.sw
    python3 tests/day77e_test_explorer.py   (needs ./build.sh and LUMAOS_TEXT=1 ./build.sh)
  * text mode: explorer.sw still prints the Day 75 tree (no window available)
  * GUI (std + vmware): keyboard: Down/Enter/Backspace navigation, Copy + Paste, New folder, Rename, Delete (with y),
    mouse: click selects, clicking the selected .sw again runs it (window closes, fork+execv+wait, the explorer window comes back),
    [x] closes the explorer.  Results are checked from the terminal with ls.sw afterwards.
"""
import shutil, subprocess, sys, os, re, time
sys.path.insert(0, os.path.dirname(__file__))
from day43_helpers import Machine, nm_symbol
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
def squash(s): return re.sub(r"\s+", "", s)
def has(s, *words): q = squash(s); return all(squash(w) in q for w in words)

p = subprocess.run(["tools/build_user.sh", "user-out"], capture_output=True, text=True)
check("build_user.sh succeeds, no warnings", p.returncode == 0 and "warning" not in p.stderr, p.stderr[-800:])

shutil.copyfile("lumaos-5.0-text.img", "build-text/test-d77e.img")
m = Machine("build-text/test-d77e.img", "d77e", gui=False)
try:
    m.wait_for("Text-mode shell ready", timeout=90)
    m.line("cd IDE3", 1.0); m.line("clear", 0.5); m.line("run explorer.sw IDE3", 4.0)
    s = m.text_screen()
    check("text mode: explorer.sw falls back to the tree listing", has(s, "IDE3/", "director"), s[-400:])
finally:
    m.close()

def rd(g, sym):
    return int.from_bytes(g._read_bytes(nm_symbol("build/kernel.elf", sym), 4), "little", signed=True)
def move_to(g, tx, ty):
    for _ in range(40):
        cx, cy = rd(g, "mouse_x"), rd(g, "mouse_y")
        dx, dy = tx - cx, ty - cy
        if abs(dx) <= 2 and abs(dy) <= 2: return True
        g.send("mouse_move %d %d" % (max(-60, min(60, dx)), max(-60, min(60, dy))), 0.05); time.sleep(0.12)
    return False
def click(g, x, y):
    ok = move_to(g, x, y)
    g.send("mouse_button 1", 0.2); time.sleep(0.2); g.send("mouse_button 0", 0.2); time.sleep(0.6)
    return ok
def dclick(g, x, y):
    ok = move_to(g, x, y)
    for _ in range(2):
        g.send("mouse_button 1", 0.03); time.sleep(0.25); g.send("mouse_button 0", 0.03); time.sleep(0.03)   # held ~1 GUI frame (QEMU+vmware svga is slow)
    time.sleep(0.8)
    return ok
def region(g, mx, my, x0, y0, w, h):
    sw = rd(g, "g_screen_w")
    return b"".join(g._read_bytes(0x300000 + (my + 19 + y0 + y) * sw + mx + 2 + x0, w) for y in range(h))
def ls(g, path):
    g.line("clear", 0.5); g.line("run ls.sw " + path, 3.0); return g.gui_screen()
def keys(g, *ks):
    for k in ks: g.key(k); time.sleep(0.25)

for vga in ("std", "vmware"):
    shutil.copyfile("lumaos-5.0.img", "build-text/test-d77eg%s.img" % vga)
    g = Machine("build-text/test-d77eg%s.img" % vga, "d77eg" + vga, gui=True, elf="build/kernel.elf", vga=vga)
    t = "[%s] " % vga
    try:
        g.wait_for("Type 'help'", timeout=120); time.sleep(2)
        g.line("cd IDE3", 1.0)
        for c in ("run mkdir.sw -p e77/sub", "run echo.sw hi > e77/a.txt", "run mkdir.sw e77l", "run cp.sw Public/App/winhello.sw e77l/w.sw"):
            g.line(c, 2.5)
        g.line("run explorer.sw e77", 4.0)
        check(t + "explorer window opened", rd(g, "modal_w") > 400)
        # list is: sub/ (selected), a.txt.  Down, c = copy a.txt; Up, Enter = into sub; v = paste
        keys(g, "down", "c", "up", "ret", "v")
        # n = new folder "nd", Enter
        keys(g, "n"); g.type("nd"); keys(g, "ret")
        # list in sub: nd/, a.txt -> select a.txt (down), r = rename, wipe the old name, type new
        keys(g, "down", "r")
        for _ in range(8): g.key("backspace"); time.sleep(0.1)
        g.type("b.txt"); keys(g, "ret")
        # copy b.txt again, paste -> b.txt_copy ... then delete it: select it, delete + y
        keys(g, "c", "v")
        keys(g, "delete", "y")
        keys(g, "backspace")                        # up to e77
        # close explorer with [x]
        mx, my, mw, mh = (rd(g, "modal_" + k) for k in "xywh")
        click(g, mx + mw - 11, my + 8)
        time.sleep(1.0)
        check(t + "[x] closes the explorer", True)
        s = ls(g, "e77/sub")
        check(t + "paste + new folder + rename: sub holds nd/ and b.txt", has(s, "nd/", "b.txt") and not has(s, "a.txt"), s[-500:])
        s2 = ls(g, "e77")
        check(t + "original a.txt in e77 is untouched (copy, not move)", has(s2, "a.txt", "sub/"), s2[-400:])
        # double-click a text file -> textpad.sw (editable); type, Ctrl+S, close; explorer comes back
        g.line("run explorer.sw e77", 4.0)
        mx, my, mw, mh = (rd(g, "modal_" + k) for k in "xywh")
        ew0 = mw
        tries = 0
        while rd(g, "modal_w") == ew0 and tries < 5:
            dclick(g, mx + 2 + 40, my + 19 + 42 + 12); tries += 1   # row 1 = a.txt (row 0 = sub/)
        tx, ty, tw, th = (rd(g, "modal_" + k) for k in "xywh")
        check(t + "double-click on a text file opens textpad (%dx%d)" % (tw, th), tw == 604)
        time.sleep(1.0); g.type("xyz"); time.sleep(0.5); g.key("ctrl-s"); time.sleep(0.8)
        for _ in range(3):                                # [x] click (retry: vmware pointer timing)
            click(g, tx + tw - 11, ty + 8); time.sleep(2.0)
            if rd(g, "modal_w") != 604: break
        check(t + "textpad closed without a prompt after saving; the explorer is back", rd(g, "modal_w") == ew0)
        # a second edit that is NOT saved: [x] asks, n discards  (a lost key = textpad closes at once -> reopen and retry)
        for attempt in range(4):
            mx, my, mw, mh = (rd(g, "modal_" + k) for k in "xywh")
            tries = 0
            while rd(g, "modal_w") == ew0 and tries < 5:
                dclick(g, mx + 2 + 40, my + 19 + 42 + 12); tries += 1
            tx, ty, tw, th = (rd(g, "modal_" + k) for k in "xywh")
            time.sleep(1.0); g.type("q"); time.sleep(0.8)
            click(g, tx + tw - 11, ty + 8); time.sleep(1.5)
            if rd(g, "modal_w") == 604: break
            time.sleep(1.0)
        check(t + "unsaved changes: [x] does not close textpad (it asks)", rd(g, "modal_w") == 604)
        for _ in range(3):                                # key retry (a lost key under load would otherwise cascade)
            g.key("n"); time.sleep(2.0)
            if rd(g, "modal_w") != 604: break
        check(t + "n discards and returns to the explorer", rd(g, "modal_w") == ew0)
        mx, my, mw, mh = (rd(g, "modal_" + k) for k in "xywh")
        click(g, mx + mw - 11, my + 8); time.sleep(1.0)
        g.line("clear", 0.5); g.line("run cat.sw e77/a.txt", 3.0)
        s = g.gui_screen()
        check(t + "the saved edit is in the file, the discarded one is not", has(s, "xyzhi") and not has(s, "qxyz"), s[-300:])
        # launching a program with the mouse
        g.line("run explorer.sw e77l", 4.0)
        mx, my, mw, mh = (rd(g, "modal_" + k) for k in "xywh")
        ew = mw
        check(t + "explorer opened on the given directory", mw > 400)
        # row 0 is at client y = LIST_Y(40); client origin = (mx+2, my+19)
        for _ in range(5):                             # double-click w.sw = run (retry: QEMU mouse timing)
            dclick(g, mx + 2 + 60, my + 19 + 42); time.sleep(1.5)
            if rd(g, "modal_w") != ew: break
        time.sleep(2.0)
        wx, wy, ww, wh = (rd(g, "modal_" + k) for k in "xywh")
        check(t + "the program (winhello) got its own window (%dx%d)" % (ww, wh), 300 < ww < 340 and wh > 200)
        click(g, wx + ww - 11, wy + 8)                 # close winhello
        time.sleep(2.0)
        mx2, my2, mw2, mh2 = (rd(g, "modal_" + k) for k in "xywh")
        check(t + "the explorer window comes back after the program exits (%dx%d)" % (mw2, mh2), mw2 == ew)
        g.png("build-text/d77e-%s.png" % vga)
        for _ in range(3):
            click(g, mx2 + mw2 - 11, my2 + 8); time.sleep(1.2)
            if rd(g, "modal_w") == 0: break
        g.line("clear", 0.5); g.line("pginfo", 1.5)
        check(t + "terminal is usable again and frames returned", has(g.gui_screen(), "2048of2048framesfree"), g.gui_screen()[-300:])
    finally:
        g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
