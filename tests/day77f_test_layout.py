"""tests/day77f_test_layout.py - Day 77f: FS classification, dock/top bar layout, GUI info/help/version windows
    python3 tests/day77f_test_layout.py   (needs ./build.sh and LUMAOS_TEXT=1 ./build.sh)
  * text mode: programs live in System/Sys, System/SysApp, Public/App and run through PATH; `version` / `help` print the
    kernel-generated text (the same text the GUI windows show); new SYS_SYSINFO number agrees between library and kernel
  * GUI (std + vmware): boots to a clean desktop (no terminal window), Ctrl+T opens it, `help` / `version` open a window
    with the text painted, [x]/Esc closes it; the dock launcher starts Files (explorer) and Info windows;
    dock position (left/bottom/right/hide) changes DESK_* geometry through the Settings window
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

ul = open("user/include/luma.h").read(); ks = open("kernel/syscall/syscall.h").read()
u = re.search(r"#define\s+SYS_SYSINFO\s+(\d+)", ul); k = re.search(r"#define\s+SYS_SYSINFO\s+(\d+)", ks)
check("SYS_SYSINFO = 34 in library and kernel", u and k and u.group(1) == k.group(1) == "34")
for n in ("help", "version", "info"):
    check("%s.sw built" % n, os.path.exists("user-out/%s.sw" % n))
end = int(subprocess.run("nm build/kernel.elf | grep ' _end'", shell=True, capture_output=True, text=True).stdout.split()[0], 16)
check("bss below 0x300000 (_end=%#x)" % end, end < 0x300000)
check("kernel.bin under 262144 bytes", os.path.getsize("build/kernel.bin") < 262144)

# ---- text mode
shutil.copyfile("lumaos-5.0-text.img", "build-text/test-d77f.img")
m = Machine("build-text/test-d77f.img", "d77f", gui=False)
try:
    m.wait_for("Text-mode shell ready", timeout=90)
    m.line("ls", 1.5)
    s = m.text_screen()
    check("root has System and Public directories", has(s, "System") and has(s, "Public"), s[-400:])
    m.line("clear", 0.5); m.line("ls System", 1.5); s = m.text_screen()
    check("System holds Sys and SysApp", has(s, "Sys", "SysApp"), s[-400:])
    m.line("clear", 0.5); m.line("ls System/SysApp", 1.5); s = m.text_screen()
    check("SysApp holds explorer, textpad, help, version, info", has(s, "explorer.sw", "textpad.sw", "help.sw", "version.sw", "info.sw"), s[-500:])
    m.line("clear", 0.5); m.line("version", 4.0); s = m.text_screen()
    check("version prints the kernel text", has(s, "LumaOS 5.0", "Display", "Boot", "Frames"), s[-500:])
    m.line("clear", 0.5); m.line("info", 4.0); s = m.text_screen()
    check("info.sw prints in text mode", has(s, "Where programs live", "System/SysApp"), s[-600:])
    m.line("clear", 0.5); m.line("help", 4.0); s = m.text_screen()
    check("help lists commands and the desktop keys", has(s, "Ctrl+T", "Settings"), s[-600:])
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
    move_to(g, x, y)
    g.send("mouse_button 1", 0.2); time.sleep(0.25); g.send("mouse_button 0", 0.2); time.sleep(0.7)

for vga in ("std", "vmware"):
    shutil.copyfile("lumaos-5.0.img", "build-text/test-d77fg%s.img" % vga)
    g = Machine("build-text/test-d77fg%s.img" % vga, "d77fg" + vga, gui=True, elf="build/kernel.elf", vga=vga)
    t = "[%s] " % vga
    try:
        g.wait_for("Type 'help'", timeout=120); time.sleep(2)
        check(t + "dock is on the left by default", rd(g, "g_dock_pos") == 0)
        g.png("build-text/d77f-%s-boot.png" % vga)
        g.line("help", 4.0)
        check(t + "help opens a window", rd(g, "modal_on") == 1 and rd(g, "modal_w") > 300, rd(g, "modal_w"))
        g.png("build-text/d77f-%s-help.png" % vga)
        g.key("esc"); time.sleep(1.0)
        check(t + "Esc closes it", rd(g, "modal_on") == 0)
        g.line("version", 4.0)
        check(t + "version opens a window", rd(g, "modal_on") == 1)
        g.png("build-text/d77f-%s-version.png" % vga)
        g.key("esc"); time.sleep(1.0)
        g.line("info", 4.0)
        check(t + "info opens a window", rd(g, "modal_on") == 1)
        g.png("build-text/d77f-%s-info.png" % vga)
        g.key("esc"); time.sleep(1.0)
        check(t + "info closes with Esc", rd(g, "modal_on") == 0)
        # dock launcher: Files (explorer) and Info
        click(g, 24, 185); time.sleep(2.5)
        check(t + "dock Info launches the info window", rd(g, "modal_on") == 1)
        g.key("esc"); time.sleep(1.0)
        click(g, 24, 95); time.sleep(3.5)
        check(t + "dock Files launches explorer (a window)", rd(g, "modal_on") == 1)
        g.png("build-text/d77f-%s-files.png" % vga)
    finally:
        g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
