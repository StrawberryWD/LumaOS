"""tests/day80_test_fslayout.py - Day 80: the 5.0 file-system layout; boots from ISO and from disk
    python3 tests/day80_test_fslayout.py   (needs ./build.sh and LUMAOS_TEXT=1 ./build.sh)
  * ISO (QEMU, text-mode and GUI std+vmware): CD0 holds BOOT/ ETC/ FONTS/; RAM0 (system volume) holds exactly the product tree:
    System/Sys, System/SysApp, Public/App, Public/Doc/welcome.txt - no test fixtures (fixture.txt, empty.txt, data.sw, err.sw);
    programs run by bare name through PATH
  * hard disk (QEMU GUI std+vmware): boots to the desktop; IDE3 has System/ and Public/ and the GUI build leaves no boot-test clutter
    (kday*/bigfile.txt are created only by the text-mode debug build's Day 38-42 self-tests)
  * doc/fs-layout.md exists and names the directories
"""
import shutil, subprocess, sys, os, re, time
sys.path.insert(0, os.path.dirname(__file__))
from day43_helpers import Machine
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
def squash(s): return re.sub(r"\s+", "", s)
def has(s, *words): q = squash(s); return all(squash(w) in q for w in words)

doc = open("doc/fs-layout.md").read()
check("doc/fs-layout.md names the tree", all(w in doc for w in ("System/", "Sys/", "SysApp/", "Public/", "App/", "Doc/", "RAM0", "IDE3")))
iso = open("lumaos-5.0.iso", "rb").read()
check("ISO holds BOOT/KERNEL.BIN, BOOT/LMFS.IMG, FONTS, ETC/LUMAOS.CFG", all(w in iso for w in (b"KERNEL.BIN", b"LMFS.IMG", b"SYS8X8.FNT", b"LUMAOS.CFG")))

def tree_checks(run, tag):
    s = run("ls RAM0", 1.5)
    check(tag + "RAM0 root: System and Public only", has(s, "System/", "Public/") and not has(s, "fixture.txt") and not has(s, "empty.txt")
          and not has(s, "welcome.txt"), s[-400:])
    s = run("ls RAM0/System/Sys", 1.5)
    check(tag + "System/Sys has the command-line tools", has(s, "ls.sw", "cat.sw", "cp.sw", "rm.sw", "mkdir.sw"), s[-400:])
    s = run("ls RAM0/System/SysApp", 1.5)
    check(tag + "System/SysApp has the GUI programs", has(s, "explorer.sw", "textpad.sw", "help.sw", "version.sw", "info.sw"), s[-400:])
    s = run("ls RAM0/Public/App", 1.5)
    check(tag + "Public/App has examples, no test fixtures", has(s, "hello.sw") and not has(s, "data.sw") and not has(s, "err.sw"), s[-400:])
    s = run("ls RAM0/Public/Doc", 1.5)
    check(tag + "Public/Doc/welcome.txt", has(s, "welcome.txt"), s[-300:])
    s = run("cat RAM0/Public/Doc/welcome.txt", 2.0)
    check(tag + "welcome.txt describes the new layout", has(s, "System/Sys", "Public/App"), s[-500:])
    s = run("hello", 2.5)
    check(tag + "a program runs by bare name (PATH)", has(s, "Hello from hello.sw"), s[-300:])

# ---- ISO, text mode
m = Machine(None, "d80t", gui=False, cdrom="lumaos-5.0-text.iso", hd=False)
try:
    m.wait_for("Text-mode shell ready", timeout=90)
    def run(cmd, wait):
        m.line("clear", 0.4); m.line(cmd, wait); return m.text_screen()
    s = run("ls CD0", 2.0)
    check("[text/ISO] CD0 root: BOOT, ETC, FONTS", has(s, "BOOT", "ETC", "FONTS"), s[-300:])
    tree_checks(run, "[text/ISO] ")
finally:
    m.close()

# ---- ISO and disk, GUI
for vga in ("std", "vmware"):
    g = Machine(None, "d80c" + vga, gui=True, elf="build/kernel.elf", vga=vga, cdrom="lumaos-5.0.iso", hd=False)
    try:
        g.wait_for("Type 'help'", timeout=120); time.sleep(2)
        def run(cmd, wait):
            g.line("clear", 0.4); g.line(cmd, wait); return g.gui_screen()
        tree_checks(run, "[GUI %s/ISO] " % vga)
        g.png("build-text/d80-%s-iso.png" % vga)
    finally:
        g.close()
    shutil.copyfile("lumaos-5.0.img", "build-text/test-d80%s.img" % vga)
    g = Machine("build-text/test-d80%s.img" % vga, "d80h" + vga, gui=True, elf="build/kernel.elf", vga=vga)
    try:
        g.wait_for("Type 'help'", timeout=120); time.sleep(2)
        g.line("ls IDE3", 2.0)
        s = g.gui_screen()
        check("[GUI %s/disk] boots; IDE3 has System/ and Public/" % vga, has(s, "System/", "Public/"), s[-400:])
        check("[GUI %s/disk] no boot self-test clutter on IDE3 (kday*, bigfile.txt)" % vga, not has(s, "kday") and not has(s, "bigfile.txt"), s[-400:])
        g.line("clear", 0.4); g.line("ls IDE3/System/Sys", 2.0)
        check("[GUI %s/disk] IDE3/System/Sys has the tools" % vga, has(g.gui_screen(), "ls.sw", "cat.sw"), g.gui_screen()[-300:])
    finally:
        g.close()
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
