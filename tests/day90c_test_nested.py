"""tests/day90c_test_nested.py - Day 90c: with a user program (Explorer) running, a Terminal command must not nest-exec
(it used to switch CR3 under Explorer -> user #PF in QEMU, triple fault on VMware). Needs build/ + the disk made by day90b."""
import os, sys, time
sys.path.insert(0, os.path.dirname(__file__)); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from day43_helpers import *
from day43_helpers import Machine
src = open("tests/day82_test_demo.py").read()
exec(src[src.index("def move_to"):src.index("DOCK_TERM, DOCK_FILES")])
fails = []
def check(n, c):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n)
LOG = "/tmp/d90c_int.log"
if os.path.exists(LOG): os.remove(LOG)
g = Machine("build-text/d90b-disk.img", "d90c", gui=True, elf="build/kernel.elf", vga="vmware", extra=["-d", "int", "-D", LOG])
try:
    time.sleep(25)
    click(g, 24, 95, wait=3)                      # Explorer (a running user program)
    click(g, 24, 47, wait=2)                      # Terminal
    g.type("textpad"); g.key("ret"); time.sleep(4)
    g.type("ls"); g.key("ret"); time.sleep(2)
    check("machine alive after running a command while Explorer is open", g.proc.poll() is None)
finally:
    g.close()
log = open(LOG, errors="replace").read()
check("no page fault / GP / double fault in the whole run", "v=0e" not in log and "v=0d" not in log and "v=08" not in log)
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
