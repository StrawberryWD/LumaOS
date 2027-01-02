#!/usr/bin/env python3
"""tests/day115_test_ime.py - Period 3: the IME engine on the host, all four modes."""
import os, subprocess, sys, tempfile
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
main = r'''#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ime.h"
int main(int argc, char **argv) {
    FILE *f = fopen("resources/ime/luma.ime", "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
    uint8_t *d = malloc(n); if (fread(d, 1, n, f) != (size_t)n) return 2;
    ime_cand_t c[45]; int k = ime_query(d, atoi(argv[1]), argv[2], c, 45);
    for (int i = 0; i < k; i++) printf("%.*s:%d ", c[i].len, (const char *)c[i].text, c[i].used);
    free(d);
    return 0; }
'''
fails = []
with tempfile.TemporaryDirectory() as t:
    open(t + "/m.c", "w").write(main)
    subprocess.run(["gcc", "-g", "-Wall", "-Wextra", "-fsanitize=address,undefined", "-fno-sanitize-recover", "-Ikernel/ime",
                    t + "/m.c", "kernel/ime/ime.c", "-o", t + "/m"], check=True)
    def q(mode, raw):
        return subprocess.run([t + "/m", str(mode), raw], capture_output=True, text=True, check=True).stdout.split()
    def check(name, mode, raw, want, top=1):
        got = q(mode, raw)
        ok = any(x.split(":")[0] == want for x in got[:top]) if want else not got
        print(("PASS " if ok else "FAIL ") + "%s %r -> %s" % (name, raw, got[:5]))
        if not ok: fails.append(name)
    check("pinyin word", 0, "nihao", "你好")
    check("pinyin word", 0, "zhongguo", "中国")
    check("pinyin single", 0, "wo", "我")
    check("pinyin word being typed", 0, "zhongg", "中国", 8)
    check("pinyin falls back to the first syllable", 0, "woxyz", "我", 5)
    check("tones", 1, "ni3hao3", "你好")
    check("tones filter", 1, "zhong1guo2", "中国")
    check("a missing tone gives nothing", 1, "nihao", "")
    check("zhuyin", 2, "su3cl3", "你好")
    check("zhuyin traditional", 2, "5j/ eji6", "中國")
    check("toned pinyin traditional", 3, "zhong1guo2", "中國")
    check("traditional character", 3, "xue2", "學", 3)
    for bad in ("", "1", "zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz", "!!", "a1a1a1"):
        for m in range(4): q(m, bad)
print("\nFAILED: %s" % fails if fails else "\nALL PASS"); sys.exit(1 if fails else 0)
