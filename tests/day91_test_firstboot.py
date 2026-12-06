"""tests/day91_test_firstboot.py - Day 91: full flow. GUI wizard install -> Finish restarts -> disk boots ALONE ->
directory skeleton present -> write a file on HD0 -> `reboot` -> data persists -> lmfscheck clean.
Needs ./build.sh (GUI) ; reuses the helpers of day90b."""
import os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(__file__)); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from day43_helpers import *
from day43_helpers import Machine
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
HD = "build-text/d90b-disk.img"                 # produced by tests/day90b_test_setupboot.py (full wizard install)
if subprocess.run([sys.executable, "tests/day90b_test_setupboot.py"], capture_output=True).returncode != 0:
    check("wizard install (day90b)", False); sys.exit(1)
def boot(name):
    g = Machine(HD, name, gui=True, elf="build/kernel.elf", vga="vmware")
    time.sleep(25); g.type("x"); time.sleep(2); g.line("", 1)       # first key opens the Terminal
    return g
g = boot("d91a")
try:
    s = g.line("ls", 2) or g.screen()
    s = g.screen()
    check("skeleton: System/ Public/ Administrator/ User/ on HD0", all(w in s for w in ("System/", "Public/", "Administrator/", "User/")), s)
    g.line("ls User", 2); s = g.screen(); check("User/User_1 exists", "User_1" in s, s)
    g.line("echo persist91 > User/User_1/p.txt", 2); g.line("cat User/User_1/p.txt", 2)
    s = g.screen(); check("write + read on HD0", s.count("persist91") >= 2, s)
    g.line("reboot", 1)
    for _ in range(40):
        if g.proc.poll() is not None: break
        time.sleep(0.5)
    check("reboot command restarts the machine", g.proc.poll() is not None)
finally:
    g.close()
g = boot("d91b")
try:
    g.line("cat User/User_1/p.txt", 2); s = g.screen()
    check("data persists across a reboot (disk boot #2)", "persist91" in s, s)
    g.line("df", 2); s = g.screen(); check("df lists HD0", "HD0" in s, s)
finally:
    g.close()
rc = subprocess.run([sys.executable, "tools/lmfscheck.py", HD, "--offset", "2048", "--ls"], capture_output=True, text=True)
check("lmfscheck clean and p.txt present", rc.returncode == 0 and "p.txt" in rc.stdout, rc.stdout[-600:] + rc.stderr)
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
