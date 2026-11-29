/* kernel/shell/cmd/set.c - DAY77c: 内置命令 set / unset（环境变量，设计见 kernel/env/env.h）
 *
 * 为什么是内置而不是 .sw：PATH 本身就是环境变量。如果 set 要靠 PATH 才能找到，那 `set PATH=` 一敲，
 * 连改回来的命令都找不到了。内置命令由 shell 先于 PATH 查找处理，所以 set / unset 永远可用（和 cd 同理）。
 *   set                 列出全部变量（NAME=VALUE）
 *   set NAME            显示一个变量的值（没有 -> 报错）
 *   set NAME=VALUE ...  设置；VALUE 里有空格时后面的词用空格接起来（"set MSG=hello world"）
 *   unset NAME...       删除（不存在也不算错） */
#include "../../core/kernel.h"
#include "../../gui/gui.h"
#include "../../core/errno.h"
#include "../../env/env.h"
#include "../shell.h"

static void err(terminal_t *t, const char *a, const char *b, const char *c)
{
    terminal_puts(t, a, TERM_COL_ERROR); terminal_puts(t, b, TERM_COL_ERROR); terminal_puts(t, c, TERM_COL_ERROR);
    terminal_newline(t);
}

void cmd_set(terminal_t *t, int argc, char **argv)
{
    char buf[ENV_NAME_MAX + ENV_VAL_MAX + 1];
    if (argc == 1) {
        for (uint32_t i = 0; env_at(i, buf, sizeof buf) >= 0; i++) { terminal_puts(t, buf, TERM_COL_DEFAULT); terminal_newline(t); }
        return;
    }
    char *eq = strchr(argv[1], '=');
    if (!eq) {
        if (argc > 2) { err(t, "usage: set [NAME[=VALUE]]", "", ""); return; }
        if (env_get(argv[1], buf, sizeof buf) < 0) { err(t, "set: ", argv[1], ": not defined"); return; }
        terminal_puts(t, buf, TERM_COL_DEFAULT); terminal_newline(t);
        return;
    }
    char val[ENV_VAL_MAX]; uint32_t n = 0;
    for (int i = 1; i < argc; i++) {
        const char *part = (i == 1) ? eq + 1 : argv[i];
        uint32_t l = (uint32_t)strlen(part);
        if (i > 1) { if (n + 1 >= sizeof val) goto too_long; val[n++] = ' '; }
        if (n + l >= sizeof val) goto too_long;
        memcpy(val + n, part, l); n += l;
    }
    val[n] = 0;
    *eq = 0;
    int r = env_set(argv[1], val);
    if (r != 0) err(t, "set: cannot set '", argv[1], r == -LUMA_EINVAL ? "': invalid name" : r == -LUMA_ENOSPC ? "': environment full" : "': value too long");
    return;
too_long:
    err(t, "set: value too long", "", "");
}

void cmd_unset(terminal_t *t, int argc, char **argv)
{
    if (argc < 2) { err(t, "usage: unset NAME...", "", ""); return; }
    for (int i = 1; i < argc; i++)
        if (env_unset(argv[i]) != 0) err(t, "unset: '", argv[i], "': invalid name");
}
