#!/usr/bin/env python3
"""tests/day104_test_fallback.py - Day 104: unknown / malformed characters must not crash. Compiles the two kernel UTF-8
decoders (font_utf8_next, z_dec) on the host and fuzzes them: they must always advance, never read past the end, and
never return an invalid code point."""
import os, re, subprocess, sys, tempfile
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
def func(path, head):
    s = open(path, encoding="utf-8").read(); i = s.index(head); return s[i:s.index("\n}\n", i) + 3]
src = "#include <stdint.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n" + \
      func("kernel/lib/font24.c", "uint32_t font_utf8_next(") + func("kernel/gui/window1.c", "static int z_dec(") + r'''
static void bad(const char *m) { puts(m); exit(1); }
static void ok_cp(uint32_t c) { if (c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) bad("invalid code point"); }
int main(void) {
    srand(104);
    for (int t = 0; t < 300000; t++) {
        int len = rand() % 12;
        char *b = malloc(len + 1);
        for (int i = 0; i < len; i++) b[i] = (char)(1 + rand() % 255);
        b[len] = 0;
        for (const char *p = b; *p; ) { const char *q = p; uint32_t c = font_utf8_next(&p); ok_cp(c);
            if (p <= q || p > b + len || c == 0) bad("font_utf8_next"); }
        for (int i = 0; i < len; ) { uint32_t c; int n = z_dec(b, len, i, &c); ok_cp(c);
            if (n < 1 || i + n > len) bad("z_dec"); i += n; }
        free(b);
    }
    const char *p = "\xC0\x80";
    if (font_utf8_next(&p) != 0xFFFD) bad("overlong NUL");
    puts("ALL PASS"); return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    open(d + "/t.c", "w").write(src)
    subprocess.run(["gcc", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover", d + "/t.c", "-o", d + "/t"], check=True)
    sys.exit(subprocess.run([d + "/t"]).returncode)
