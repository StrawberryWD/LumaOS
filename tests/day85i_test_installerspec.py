#!/usr/bin/env python3
"""Day 85: installer spec exists and is consistent with the real code/layout."""
import re, sys, os
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
s = open(os.path.join(root, "doc/installer-spec.md"), encoding="utf-8").read()
ok = True
def chk(c, m):
    global ok
    print(("PASS " if c else "FAIL ") + m); ok &= bool(c)
for st in ["探测", "分区", "格式化", "复制", "引导写入"]:
    chk(st in s, f"stage {st}")
for k in ["LBA 0", "LBA 1..4", "LBA 6..1029", "LBA 2048", "0x4C", "0xAA55", "DISK_INFO", "DISK_READ", "DISK_WRITE", "SETUP_OP", "setup.sw", "HD0", "失败回退", "最后写 LBA 0"]:
    chk(k in s, f"mentions {k}")
# layout facts must match build.sh / mbr.asm
b = open(os.path.join(root, "build.sh")).read()
chk("seek=1 " in b and "seek=6 " in b, "build.sh: loader at LBA1, kernel at LBA6")
chk("TIMES 510" in open(os.path.join(root, "boot/mbr.asm")).read(), "mbr.asm pads to 510")
chk(os.path.exists(os.path.join(root, "doc/lmfs-spec.md")), "lmfs-spec referenced exists")
sys.exit(0 if ok else 1)
