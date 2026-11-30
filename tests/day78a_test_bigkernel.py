"""tests/day78a_test_bigkernel.py - Day 78a: the kernel limit is 512 KB now (was 256 KB)
    python3 tests/day78a_test_bigkernel.py      (builds its own padded kernels: build-pad/, build-padchs/)
A padded build (LUMAOS_PAD_KERNEL=480000) appends a recognisable pattern to kernel.bin. If a loader stops reading at 256 KB,
the memory after 0x10000+262144 is not the pattern. Checked on all three loaders: hard disk (INT 13h extensions),
hard disk CHS fallback, CD (El Torito). The kernel itself must still boot and run a command. Also: a kernel above the limit
is a build ERROR.
"""
import shutil, subprocess, sys, os, time
sys.path.insert(0, os.path.dirname(__file__))
from day43_helpers import Machine
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n)
    if not c: fails.append(n); print(x)
N = 480000
def build(env_extra, tag):
    env = dict(os.environ, LUMAOS_TEXT="1", LUMAOS_PAD_KERNEL=str(N), **env_extra)
    p = subprocess.run(["./build.sh"], env=env, capture_output=True, text=True)
    return p
p = build({"BUILD": "build-pad", "IMG": "lumaos-5.0-pad.img"}, "pad")
if not os.path.exists("build-text/kernel.bin"): subprocess.run(["./build.sh"], env=dict(os.environ, LUMAOS_TEXT="1"), capture_output=True)
check("padded build succeeds (kernel.bin = %d)" % N, p.returncode == 0 and os.path.getsize("build-pad/kernel.bin") == N, p.stdout[-400:] + p.stderr[-400:])
p = build({"BUILD": "build-padchs", "IMG": "lumaos-5.0-padchs.img", "LUMAOS_FORCE_CHS": "1"}, "padchs")
check("padded CHS build succeeds", p.returncode == 0 and os.path.getsize("build-padchs/kernel.bin") == N, p.stdout[-400:] + p.stderr[-400:])
p = subprocess.run(["./build.sh"], env=dict(os.environ, LUMAOS_TEXT="1", LUMAOS_PAD_KERNEL="540000", BUILD="build-padbig", IMG="lumaos-5.0-padbig.img"),
                   capture_output=True, text=True)
check("a kernel above 512 KB is a build error", p.returncode != 0 and "exceeds loader capacity" in (p.stdout + p.stderr), p.stdout[-300:] + p.stderr[-300:])

def pattern_ok(m, addr):
    b = bytes(m._read_bytes(addr, 64))
    return b"LUMAPAD!" in b
def check_machine(m, tag):
    m.wait_for("Text-mode shell ready", timeout=120)
    base = max(os.path.getsize("build-text/kernel.bin"), 262144)        # first byte after the real kernel (or after 256 KB if it is bigger)
    check(tag + ": pattern just past the old 256 KB limit / the real kernel is in memory", pattern_ok(m, 0x10000 + base + 64))
    check(tag + ": pattern at 384 KB", pattern_ok(m, 0x10000 + 393216 + 64))
    check(tag + ": pattern at the very end of the 480000-byte kernel", pattern_ok(m, 0x10000 + N - 64))
    m.line("version", 4.0)
    s = m.text_screen()
    check(tag + ": kernel runs (version)", "LumaOS" in s, s[-300:])

shutil.copyfile("lumaos-5.0-pad.img", "build-text/test-d78a1.img")
m = Machine("build-text/test-d78a1.img", "d78a1", gui=False)
try: check_machine(m, "hard disk")
finally: m.close()
shutil.copyfile("lumaos-5.0-padchs.img", "build-text/test-d78a2.img")
m = Machine("build-text/test-d78a2.img", "d78a2", gui=False)
try: check_machine(m, "CHS fallback")
finally: m.close()
m = Machine(None, "d78a3", gui=False, cdrom="lumaos-5.0-pad.iso", hd=False)
try: check_machine(m, "CD")
finally: m.close()
shutil.rmtree("build-padbig", ignore_errors=True)
print("\nFAILED: %s" % fails if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
