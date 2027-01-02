# Retired tests (Day 84 weekly regression)

`tests/retired/` keeps tests that no longer match LumaOS 5.0. `tests/run_all.py` does not run them. Nothing was retired because a kernel feature broke: every one
failed in the 5.0 full regression for one of these reasons, and the feature it checked is covered by a newer test (or by a tool) as noted.

| Reason | Tests | Covered now by |
|---|---|---|
| Built-in shell commands removed in Day 77c (`read`, `ls`, `type`, `create`, `rm`, `mkdir`, `show`, `cat` builtins became `.sw` programs on PATH) | day20, 21, 24, 26, 27, 28, 38_create_shell, 40_read_shell, 41_rm_shell, 42_dirs_shell, 43_write_lmfs, 69 | day77b/77c/77f (file writes, coreutils, layout), day83 (LMFS driver vs. independent checker) |
| Boot self-test log scraping on a screen that now scrolls (the text console shows the last 25 lines; sampling races the boot) | day38_lmfs_create, day39_lmfs_write | day40–42 (still passing), day64 fstress, day83 |
| Assume a terminal window is open at boot or look for the old terminal output (since Day 77f the desktop starts empty, `version`/`help`/`info` are GUI windows) | day43_pre3/pre4/write_gui/elf, day44–56 `*_gui`, day57_ui, day61, day72 (cursor blink assertion) | day77f, day78a, day82 (GUI/terminal demo) |
| Programs/fixtures moved or removed from the volume roots (`IDE3/hello.sw` → `Public/App/`, `RAM0/fixture.txt`, `RAM0/welcome.txt`) and printed text parsed with the old layout | day44–52 (elf/run/args/syscall/write/exit), day53 paging, day60 (96-sector kernel limit, ISO recipe), day62, day63, day70, day74, day75 | day76/77/77a/77b (execve, fork, stdin, writes), day78a (512 KB kernel), day80 (layout), day81 (final ISO), day83 |

Ports that would be worth doing later: day70 (errno) and day74 (fileio self-checks) only need their path constants updated to `Public/App/…` and `CD0/ETC/FIXTURE.TXT`;
day72's cursor-blink check needs a terminal window opened first (dock → Terminal).

Also fixed while running the regression: day79's clean-build test deletes `build-text/` (now recreated by `tests/run_all.py`), and `fstress` re-counts the
free blocks/inodes from the bitmaps before it takes its baseline.
| The built-in `write` editor was removed (Day 113-119 Period 1); `write` now opens Textpad | day25_test_write, day25_test_write_extra | day113_test_zh_ui (Textpad open / edit / save), day77f |
