#!/usr/bin/env python3
"""tests/day113_test_zh_ui.py - Day 113-119 Period 1: Chinese UI. textpad must keep Chinese text intact through
open / edit / save (it used to turn every non-ASCII byte into '?'). Screenshots of explorer, textpad and setup for review."""
import os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(__file__)); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from day43_helpers import Machine
fails = []
def check(n, c, x=""):
    print(("PASS " if c else "FAIL ") + n, flush=True)
    if not c: fails.append(n); print(x)
def text(g): return g.screen().encode("latin-1", "replace").decode("utf-8", "replace")
os.makedirs("build-text", exist_ok=True)
try:
    r = subprocess.run(["./build.sh"], env=dict(os.environ, LUMA_SYS_EXTRA="doc/欢迎.txt:zh.txt"), capture_output=True)
    check("test image builds", r.returncode == 0, r.stdout[-1500:])
    g = Machine(None, "d113", gui=True, elf="build/kernel.elf", vga="std", cdrom="lumaos-5.0.iso", hd=False)
    try:
        g.wait_for("Type 'help'", timeout=150); time.sleep(3)
        check("boot banner is Chinese", "输入 help 查看命令" in text(g), text(g)[-300:])
        g.line("textpad zh.txt", 3.5); g.png("build-text/d113_textpad.png")
        g.key("right"); g.key("right"); g.key("backspace"); g.type("X"); time.sleep(0.5); g.png("build-text/d113_textpad_edit.png")
        g.key("ctrl-s"); time.sleep(1.5); g.key("ctrl-c"); time.sleep(1.5)
        g.line("clear", 1.0); g.line("cat zh.txt", 2.5); s = text(g)
        check("saved file keeps the Chinese text; backspace removed one whole character",
              "欢X使用 LumaOS" in s and "运行示例程序" in s and "?" not in s.split("cat zh.txt")[-1], s[-700:])
        # the old `write` editor is gone: `write` opens Textpad, and reopening a file keeps its content
        g.line("write n.txt", 3.5); g.type("hello"); time.sleep(0.8); g.key("ctrl-s"); time.sleep(1.2); g.key("ctrl-c"); time.sleep(1.5)
        g.line("write n.txt", 3.5); g.png("build-text/d113_write.png"); g.key("ctrl-c"); time.sleep(1.5)
        g.line("clear", 1.0); g.line("cat n.txt", 2.5)
        check("`write` creates and saves through Textpad; reopening does not overwrite", "hello" in text(g), text(g)[-400:])
        g.line("explorer", 3.5); g.png("build-text/d113_explorer.png"); g.key("ctrl-c"); time.sleep(1.5)
        g.line("setup", 5.0); g.png("build-text/d113_setup1.png")
    finally:
        g.close()
finally:
    subprocess.run(["./build.sh"], capture_output=True, check=True)
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
