/* user/programs/explorer.c - DAY75 文本树 + DAY77e 图形界面
 *   explorer.sw [-t] [路径]
 * 默认在 GUI 里开一个窗口（Day 77e，见文件末尾的 gui_main）：列目录、点击选中、再点一次/回车进入、
 * 上一级、复制/粘贴/删除/新建文件夹/重命名，双击（或回车）目录 = 进入，双击 .sw = 运行，双击别的文件 = 用 textpad.sw 打开编辑。文本模式（没有窗口）或加 -t 时退回
 * 下面这个 Day 75 的目录树输出。
 *
 * DAY75 文本版说明：
 *
 * 不带参数：列出所有已挂载的卷，每个卷展开两层。带路径：从那里完整展开（最深 8 层）。
 *     IDE3/
 *     |-- docs/
 *     |   `-- readme.txt (120 B)
 *     |-- hello.sw (644 B)
 *     `-- notes.txt (1.5 KB)
 *     1 directory, 3 files, 2.3 KB
 * 目录在前，按字母（不分大小写）；大小 < 1KB 显示字节，之后显示 KB/MB（一位小数，整数运算——没有浮点）。
 * 每层目录用 malloc 读入、排序，画完这一层（含子树）就 free，所以内存占用 = 深度 x 目录大小，不是整棵树。
 * 路径超过内核的 159 字符上限或层数超过 8 的分支会写 "[...]" 而不是崩。
 * 为什么不是“带键盘操作的交互式”：LumaOS 的 stdin 还不能读（没有键盘输入的系统调用），以后补上再升级。 */
#include "../include/luma.h"
#include "../include/uilang.h"

#define MAX_DEPTH 8
static unsigned n_dirs, n_files, total_bytes;

static void put_size(unsigned n)
{
    if (n < 1024) printf("%u B", n);
    else if (n < 1024 * 1024) printf("%u.%u KB", n / 1024, (n % 1024) * 10 / 1024);
    else printf("%u.%u MB", n / (1024 * 1024), (n % (1024 * 1024)) * 10 / (1024 * 1024));
}

static int by_name(const void *pa, const void *pb)
{
    const dirent_t *a = pa, *b = pb;
    if (a->type != b->type) return a->type == DT_DIR ? -1 : 1;
    return strcasecmp(a->name, b->name);
}

/* prefix = 这一层条目前面要画的竖线缀；depth_left = 还允许再下几层 */
static void walk(const char *path, const char *prefix, int depth_left)
{
    size_t cap = 16, n = 0;
    dirent_t *v = malloc(cap * sizeof *v);
    if (!v) { printf("%s[out of memory]\n", prefix); return; }
    int r;
    for (;;) {
        if (n == cap) {
            dirent_t *nv = realloc(v, cap * 2 * sizeof *v);
            if (!nv) break;
            v = nv; cap *= 2;
        }
        r = readdir(path, (unsigned)n, &v[n]);
        if (r != 1) break;
        n++;
    }
    qsort(v, n, sizeof *v, by_name);
    for (size_t i = 0; i < n; i++) {
        int last = (i + 1 == n);
        printf("%s%s%s", prefix, last ? "`-- " : "|-- ", v[i].name);
        if (v[i].type == DT_FILE) {
            printf(" (");
            put_size(v[i].size);
            printf(")\n");
            n_files++; total_bytes += v[i].size;
            continue;
        }
        printf("/\n");
        n_dirs++;
        if (depth_left <= 0) {
            printf("%s%s[...]\n", prefix, last ? "    " : "|   ");
            continue;
        }
        char child[160], sub[160];
        size_t pl = strlen(path);
        int need = (int)pl + 1 + (int)strlen(v[i].name) + 1;
        if (need > (int)sizeof child) { printf("%s%s[path too long]\n", prefix, last ? "    " : "|   "); continue; }
        strcpy(child, path);
        if (pl && child[pl - 1] != '/') strcat(child, "/");
        strcat(child, v[i].name);
        if (strlen(prefix) + 5 > sizeof sub) continue;
        strcpy(sub, prefix); strcat(sub, last ? "    " : "|   ");
        walk(child, sub, depth_left - 1);
    }
    free(v);
}

static void summary(void)
{
    printf("%u %s, %u %s, ", n_dirs, n_dirs == 1 ? "directory" : "directories", n_files, n_files == 1 ? "file" : "files");
    put_size(total_bytes);
    putchar('\n');
}

static int tree_main(int argc, char **argv)
{
    if (argc > 1) {
        stat_t st;
        if (stat(argv[1], &st) != 0) {
            dprintf(STDERR_FILENO, "explorer: cannot access '%s': %s\n", argv[1], strerror(errno));
            return 1;
        }
        printf("%s%s\n", argv[1], st.type == DT_DIR ? "/" : "");
        if (st.type == DT_DIR) walk(argv[1], "", MAX_DEPTH);
        else { n_files = 1; total_bytes = st.size; }
        summary();
        return 0;
    }
    dirent_t vol;                                   /* 无参数：所有卷，各展开两层 */
    for (unsigned i = 0; readdir("", i, &vol) == 1; i++) {
        printf("%s/\n", vol.name);
        walk(vol.name, "", 1);
    }
    summary();
    return 0;
}


/* ===================== DAY77e：图形界面 ===================== */
#define ROWH      g_rowh      /* DAY105: 12, or 18 when a name / the path is not ASCII (14 px font) */
static int g_rowh = 12;
#define BTN_Y     4
#define BTN_H     14
#define LIST_Y    40
#define PMAX_E    160

typedef struct { const char *label; int x, w; } btn_t;
static const btn_t g_btn[] = {
    { "Up", 4, 28 }, { "New dir", 36, 60 }, { "Rename", 100, 52 }, { "Delete", 156, 52 }, { "Copy", 212, 36 }, { "Paste", 252, 44 },
};
#define NBTN ((int)(sizeof g_btn / sizeof g_btn[0]))
enum { M_BROWSE, M_INPUT, M_CONFIRM };
enum { A_MKDIR, A_RENAME };

static int g_w, g_h;
static char g_path[PMAX_E];                  /* "" = 卷列表 */
static dirent_t *g_ents; static int g_n, g_sel, g_top;
static char g_clip[PMAX_E];
static int g_mode, g_action;
static char g_in[56];
static char g_msg[72];
static unsigned g_sig;                                    /* 目录内容的“指纹”，轮询时用来发现外部改动 */

#define text_u ui_text
static int rows_visible(void) { int r = (g_h - LIST_Y - 16) / ROWH; return r < 1 ? 1 : r; }

static void load(void)
{
    free(g_ents); g_ents = NULL; g_n = 0;
    size_t cap = 16;
    g_ents = malloc(cap * sizeof *g_ents);
    if (!g_ents) return;
    for (;;) {
        if ((size_t)g_n == cap) {
            dirent_t *nv = realloc(g_ents, cap * 2 * sizeof *nv);
            if (!nv) break;
            g_ents = nv; cap *= 2;
        }
        if (readdir(g_path, (unsigned)g_n, &g_ents[g_n]) != 1) break;
        g_n++;
    }
    qsort(g_ents, (size_t)g_n, sizeof *g_ents, by_name);
    if (g_sel >= g_n) g_sel = g_n - 1;
    if (g_sel < 0) g_sel = 0;
    if (g_top > g_sel) g_top = g_sel;
}

static void ensure_visible(void)
{
    int r = rows_visible();
    if (g_sel < g_top) g_top = g_sel;
    if (g_sel >= g_top + r) g_top = g_sel - r + 1;
    if (g_top < 0) g_top = 0;
}

static void say(const char *fmt, const char *a)
{
    snprintf(g_msg, sizeof g_msg, fmt, a ? a : "");
}

static int sel_path(char *out, size_t cap)
{
    if (g_n == 0) return -1;
    return fs_join(out, cap, g_path, g_ents[g_sel].name);
}

static void size_str(char *o, size_t cap, unsigned n)
{
    if (n < 1024) snprintf(o, cap, "%u B", n);
    else if (n < 1024 * 1024) snprintf(o, cap, "%u.%u KB", n / 1024, (n % 1024) * 10 / 1024);
    else snprintf(o, cap, "%u.%u MB", n / (1024 * 1024), (n % (1024 * 1024)) * 10 / (1024 * 1024));
}

/* 目录指纹：条目数 + 每项的名字/大小/类型混起来。别的程序（或另一个终端）改了目录，指纹就变。 */
static unsigned dir_signature(void)
{
    unsigned h = 2166136261u;
    dirent_t d;
    unsigned i;
    for (i = 0; readdir(g_path, i, &d) == 1; i++) {
        h = (h ^ d.size) * 16777619u; h = (h ^ d.type) * 16777619u;
        for (const char *c = d.name; *c; c++) h = (h ^ (unsigned char)*c) * 16777619u;
    }
    return (h ^ i) * 16777619u;
}

static void load_sig(void) { load(); g_sig = dir_signature(); }

static void draw(void)
{
    g_rowh = has_high(g_path) ? 18 : 12;
    for (int i = 0; i < g_n; i++) if (has_high(g_ents[i].name)) g_rowh = 18;
    win_clear(WC_WIN_BODY);
    for (int i = 0; i < NBTN; i++) {
        win_frame(g_btn[i].x, BTN_Y, g_btn[i].w, BTN_H, WC_PANEL_BORDER);
        static const char *const sc[6] = { "向上", "新建", "改名", "删除", "复制", "粘贴" }, *const tc[6] = { "向上", "新增", "改名", "刪除", "複製", "貼上" };
        const char *l = tr(g_btn[i].label, sc[i], tc[i]);
        ui_text(g_btn[i].x + (g_btn[i].w - text_units(l) * 8) / 2, BTN_Y + 3, WC_TEXT, l);
    }
    win_rect(4, 22, g_w - 8, 14, WC_POPUP_BG);
    win_frame(4, 22, g_w - 8, 14, WC_PANEL_BORDER);
    char pb[PMAX_E + 8];
    snprintf(pb, sizeof pb, "%s", g_path[0] ? g_path : tr("(volumes)", "（所有磁盘）", "（所有磁碟）"));
    int maxc = (g_w - 16) / 8;
    int pl = (int)strlen(pb);
    const char *shown = pl > maxc ? pb + (pl - maxc) : pb;
    while (((unsigned char)*shown & 0xC0) == 0x80) shown++;   /* DAY105: start on a character boundary */
    text_u(8, 25, WC_TEXT, shown);
    int r = rows_visible();
    for (int i = 0; i < r && g_top + i < g_n; i++) {
        int idx = g_top + i, y = LIST_Y + i * ROWH;
        const dirent_t *e = &g_ents[idx];
        int fg = WC_TEXT;
        if (idx == g_sel) { win_rect(4, y - 1, g_w - 8, ROWH, WC_HILITE); fg = WC_HILITE_TEXT; }
        char nm[60];
        snprintf(nm, sizeof nm, "%s%s", e->name, e->type == DT_DIR ? "/" : "");
        text_u(8, y + (ROWH - 10) / 2, fg, nm);
        if (e->type == DT_FILE) {
            char sz[24]; size_str(sz, sizeof sz, e->size);
            win_text(g_w - 12 - (int)strlen(sz) * 8, y + (ROWH - 10) / 2, fg, sz);
        }
    }
    if (g_n == 0) ui_text(8, LIST_Y + 1, WC_TEXT2, tr("(empty)", "（空）", "（空）"));
    win_rect(0, g_h - 14, g_w, 14, WC_POPUP_BG);
    char st[96];
    if (g_mode == M_INPUT) snprintf(st, sizeof st, "%s: %s_", g_action == A_MKDIR ? tr("New folder", "新建文件夹", "新增資料夾") : tr("Rename to", "改名为", "改名為"), g_in);
    else if (g_mode == M_CONFIRM) snprintf(st, sizeof st, tr("Delete '%s'? (y/n)", "删除“%s”？(y/n)", "刪除「%s」？(y/n)"), g_n ? g_ents[g_sel].name : "");
    else if (g_msg[0]) snprintf(st, sizeof st, "%s", g_msg);
    else snprintf(st, sizeof st, tr("%d items%s", "%d 项%s", "%d 個項目%s"), g_n, g_clip[0] ? tr("  [clipboard]", "  [剪贴板]", "  [剪貼簿]") : "");
    text_u(4, g_h - 11, WC_TEXT, st);
    win_present();
}

static void go_up(void)
{
    char *s;
    size_t n = strlen(g_path);
    while (n > 0 && g_path[n - 1] == '/') g_path[--n] = 0;
    s = strrchr(g_path, '/');
    if (s) *s = 0; else g_path[0] = 0;
    g_sel = g_top = 0; load_sig();
}

/* 在 PATH（环境变量，":" 分隔，"." = 当前目录）里找程序，找到返回 1 并把完整路径写进 out */
static int find_prog(const char *name, char *out, size_t cap)
{
    const char *pa = getenv("PATH");
    char dir[PMAX_E];
    stat_t st;
    if (!pa || !*pa) pa = ".:IDE3/System/Sys:IDE3/System/SysApp:IDE3/Public/App:RAM0/System/Sys:RAM0/System/SysApp:RAM0/Public/App";
    while (*pa) {
        size_t n = 0;
        while (pa[n] && pa[n] != ':') n++;
        if (n < sizeof dir) {
            memcpy(dir, pa, n); dir[n] = 0;
            if (strcmp(dir, ".") == 0) { if (!getcwd(dir, sizeof dir)) dir[0] = 0; }
            if (dir[0] && fs_join(out, cap, dir, name) == 0 && stat(out, &st) == 0 && st.type == DT_FILE) return 1;
        }
        pa += n; if (*pa == ':') pa++;
    }
    return 0;
}

/* 运行 prog（完整路径），可选一个参数 arg。DAY78a：不再等它结束——子进程有自己的窗口，和 Explorer 同时存在；
 * 子进程结束由主循环里的 wait_nohang 收尸。 */
static int g_children;
static int launch(const char *prog, const char *arg)
{
    int pid = fork();
    if (pid == 0) {
        char *av[] = { (char *)fs_basename(prog), (char *)arg, NULL };
        execv(prog, av);
        exit(127);
    }
    if (pid < 0) say(tr("cannot start: %s", "无法启动：%s", "無法啟動：%s"), strerror(errno));
    else { g_children++; say(tr("started '%s'", "已启动 %s", "已啟動 %s"), fs_basename(prog)); }
    return 0;
}

/* 收掉已经结束的子进程；返回 1 = 有变化（要重画）。 */
static int reap_children(void)
{
    int changed = 0, st = 0, pid;
    while (g_children > 0 && (pid = wait_nohang(&st)) > 0) {
        g_children--; changed = 1;
        if (WIFEXITED(st) && WEXITSTATUS(st) == 127) say(tr("cannot run the program%s", "无法运行该程序%s", "無法執行該程式%s"), "");
        else say(tr("program finished%s", "程序已结束%s", "程式已結束%s"), "");
    }
    return changed;
}

static int open_sel(void)
{
    if (g_n == 0) return 0;
    const dirent_t *e = &g_ents[g_sel];
    char p[PMAX_E];
    if (sel_path(p, sizeof p) != 0) { say(tr("path too long%s", "路径太长%s", "路徑太長%s"), ""); return 0; }
    if (e->type == DT_DIR) {
        strcpy(g_path, p); g_sel = g_top = 0; g_msg[0] = 0; load_sig();
        return 0;
    }
    size_t l = strlen(e->name);
    if (l > 3 && strcmp(e->name + l - 3, ".sw") == 0) return launch(p, NULL);
    char tp[PMAX_E];
    if (!find_prog("textpad.sw", tp, sizeof tp)) { say(tr("textpad.sw not found in PATH%s", "找不到文本编辑器%s", "找不到文字編輯器%s"), ""); return 0; }
    int r = launch(tp, p);
    if (r == 0) { load_sig(); ensure_visible(); }              /* 编辑器可能改了文件（大小变了） */
    return r;
}

static void do_mkdir(const char *name)
{
    char p[PMAX_E];
    if (!g_path[0]) { say(tr("cannot create a folder here%s", "这里不能新建文件夹%s", "這裡不能新增資料夾%s"), ""); return; }
    if (!name[0] || strchr(name, '/')) { say(tr("invalid name%s", "名称无效%s", "名稱無效%s"), ""); return; }
    if (fs_join(p, sizeof p, g_path, name) != 0 || mkdir(p) != 0) { say(tr("mkdir failed: %s", "新建失败：%s", "新增失敗：%s"), strerror(errno)); return; }
    load_sig();
    for (int i = 0; i < g_n; i++) if (strcmp(g_ents[i].name, name) == 0) g_sel = i;
    ensure_visible(); say(tr("created '%s'", "已创建 %s", "已建立 %s"), name);
}

static void do_rename(const char *name)
{
    char src[PMAX_E], dst[PMAX_E];
    if (g_n == 0 || !g_path[0]) { say(tr("nothing to rename%s", "没有可改名的项目%s", "沒有可改名的項目%s"), ""); return; }
    if (!name[0] || strchr(name, '/')) { say(tr("invalid name%s", "名称无效%s", "名稱無效%s"), ""); return; }
    sel_path(src, sizeof src);
    if (fs_join(dst, sizeof dst, g_path, name) != 0) { say(tr("path too long%s", "路径太长%s", "路徑太長%s"), ""); return; }
    stat_t st;
    if (stat(dst, &st) == 0) { say(tr("'%s' already exists", "%s 已存在", "%s 已存在"), name); return; }
    int rc;
    if (g_ents[g_sel].type == DT_FILE) rc = rename(src, dst);
    else rc = (fs_copy_tree("explorer", src, dst, 1) == 0 && fs_remove("explorer", src, 1, 0) == 0) ? 0 : -1;
    if (rc != 0) { say(tr("rename failed: %s", "改名失败：%s", "改名失敗：%s"), strerror(errno)); return; }
    load_sig();
    for (int i = 0; i < g_n; i++) if (strcmp(g_ents[i].name, name) == 0) g_sel = i;
    ensure_visible(); say(tr("renamed to '%s'", "已改名为 %s", "已改名為 %s"), name);
}

static void do_delete(void)
{
    char p[PMAX_E];
    if (g_n == 0 || !g_path[0] || sel_path(p, sizeof p) != 0) return;
    char nm[60]; strcpy(nm, g_ents[g_sel].name);
    if (fs_remove("explorer", p, 1, 0) != 0) { say(tr("delete failed: %s", "删除失败：%s", "刪除失敗：%s"), strerror(errno)); return; }
    load_sig(); ensure_visible(); say(tr("deleted '%s'", "已删除 %s", "已刪除 %s"), nm);
}

static void do_copy(void)
{
    if (g_n == 0 || !g_path[0]) return;
    sel_path(g_clip, sizeof g_clip);
    say(tr("copied '%s'", "已复制 %s", "已複製 %s"), g_ents[g_sel].name);
}

static void do_paste(void)
{
    if (!g_clip[0]) { say(tr("clipboard is empty%s", "剪贴板是空的%s", "剪貼簿是空的%s"), ""); return; }
    if (!g_path[0]) { say(tr("cannot paste here%s", "这里不能粘贴%s", "這裡不能貼上%s"), ""); return; }
    stat_t st;
    if (stat(g_clip, &st) != 0) { say(tr("source is gone%s", "源文件已不存在%s", "來源檔案已不存在%s"), ""); g_clip[0] = 0; return; }
    char dst[PMAX_E];
    if (fs_join(dst, sizeof dst, g_path, fs_basename(g_clip)) != 0) { say(tr("path too long%s", "路径太长%s", "路徑太長%s"), ""); return; }
    if (stat(dst, &st) == 0) {                       /* 同名：加 "_copy" */
        char base[60]; const char *bn = fs_basename(g_clip);
        int k = (int)strlen(bn); if (k > 50) k = 50;          /* DAY106: room for "_copy", cut between characters */
        while (k > 0 && ((unsigned char)bn[k] & 0xC0) == 0x80) k--;
        snprintf(base, sizeof base, "%.*s_copy", k, bn);
        if (fs_join(dst, sizeof dst, g_path, base) != 0 || stat(dst, &st) == 0) { say(tr("name already used%s", "名称已被使用%s", "名稱已被使用%s"), ""); return; }
    }
    if (fs_copy_tree("explorer", g_clip, dst, 1) != 0) { say(tr("paste failed: %s", "粘贴失败：%s", "貼上失敗：%s"), strerror(errno)); return; }
    load_sig(); say(tr("pasted '%s'", "已粘贴 %s", "已貼上 %s"), fs_basename(dst));
}

static void button(int i)
{
    g_msg[0] = 0;
    switch (i) {
    case 0: go_up(); break;
    case 1: if (!g_path[0]) { say(tr("cannot create a folder here%s", "这里不能新建文件夹%s", "這裡不能新增資料夾%s"), ""); break; } g_mode = M_INPUT; g_action = A_MKDIR; g_in[0] = 0; break;
    case 2: if (g_n == 0 || !g_path[0]) break; g_mode = M_INPUT; g_action = A_RENAME; snprintf(g_in, sizeof g_in, "%s", g_ents[g_sel].name); break;
    case 3: if (g_n == 0 || !g_path[0]) break; g_mode = M_CONFIRM; break;
    case 4: do_copy(); break;
    case 5: do_paste(); break;
    }
}

static int gui_main(const char *start)
{
    g_w = 520; g_h = 300;
    if (win_open("Explorer", &g_w, &g_h) != 0) return -1;
    char cwd[PMAX_E];
    if (!start && getcwd(cwd, sizeof cwd)) start = cwd;          /* 默认从当前目录开始 */
    if (start) fs_trim(g_path, start, sizeof g_path);
    if (g_path[0] && !fs_is_dir(g_path)) g_path[0] = 0;
    load_sig(); draw();
    luma_wevent_t ev;
    for (;;) {
        /* 轮询：最多等 1 秒；没事件时看一眼目录指纹，被别的程序改过就自动刷新 */
        int got = win_event(&ev, WIN_TIMEOUT(1000));
        if (got < 0) break;
        if (reap_children()) draw();
        if (got == 0) {
            if (g_mode == M_BROWSE && dir_signature() != g_sig) { load_sig(); ensure_visible(); draw(); }
            continue;
        }
        if (ev.type == WE_CLOSE) break;
        if (ev.type == WE_RESIZE) { g_w = ev.a; g_h = ev.b; ensure_visible(); draw(); continue; }   /* DAY91b：最大化/还原 */
        if (ev.type == WE_MOUSE_DOWN && g_mode == M_BROWSE) {
            if (ev.b >= BTN_Y && ev.b < BTN_Y + BTN_H) {
                for (int i = 0; i < NBTN; i++)
                    if (ev.a >= g_btn[i].x && ev.a < g_btn[i].x + g_btn[i].w) button(i);
            } else if (ev.b >= LIST_Y && ev.b < g_h - 16) {
                int idx = g_top + (ev.b - LIST_Y) / ROWH;
                g_msg[0] = 0;
                if (idx < g_n) {
                    g_sel = idx;
                    if (ev.d >= 2 && open_sel() != 0) break;      /* 双击（内核数连击） */
                }
            }
        } else if (ev.type == WE_WHEEL && g_mode == M_BROWSE) {
            g_top -= ev.c * 3;
            if (g_top > g_n - rows_visible()) g_top = g_n - rows_visible();
            if (g_top < 0) g_top = 0;
        } else if (ev.type == WE_KEY) {
            int k = ev.a;
            if (g_mode == M_INPUT) {
                size_t l = strlen(g_in);
                if (k == '\n' || k == '\r') { g_mode = M_BROWSE; if (g_action == A_MKDIR) do_mkdir(g_in); else do_rename(g_in); }
                else if (k == KEY_ESC) { g_mode = M_BROWSE; g_msg[0] = 0; }
                else if ((k == 8 || k == 127) && l) { do l--; while (l && ((unsigned char)g_in[l] & 0xC0) == 0x80); g_in[l] = 0; }   /* DAY106: whole character */
                else if (k >= 32 && k < 127 && l < sizeof g_in - 1) { g_in[l] = (char)k; g_in[l + 1] = 0; }
            } else if (g_mode == M_CONFIRM) {
                g_mode = M_BROWSE;
                if (k == 'y' || k == 'Y') do_delete(); else say(tr("cancelled%s", "已取消%s", "已取消%s"), "");
            } else {
                g_msg[0] = 0;
                if (k == KEY_UP && g_sel > 0) g_sel--;
                else if (k == KEY_DOWN && g_sel + 1 < g_n) g_sel++;
                else if (k == KEY_PGUP) g_sel = g_sel > rows_visible() ? g_sel - rows_visible() : 0;
                else if (k == KEY_PGDN) g_sel = g_sel + rows_visible() < g_n ? g_sel + rows_visible() : (g_n ? g_n - 1 : 0);
                else if (k == KEY_HOME) g_sel = 0;
                else if (k == KEY_END) g_sel = g_n ? g_n - 1 : 0;
                else if (k == '\n' || k == '\r') { if (open_sel() != 0) break; }
                else if (k == 8 || k == KEY_LEFT) go_up();
                else if (k == KEY_DEL) button(3);
                else if (k == 'n' || k == 'N') button(1);
                else if (k == 'r' || k == 'R') button(2);
                else if (k == 'c' || k == 'C') button(4);
                else if (k == 'v' || k == 'V') button(5);
                ensure_visible();
            }
        }
        draw();
    }
    win_close();
    free(g_ents);
    return 0;
}

int main(int argc, char **argv)
{
    uilang_init();
    int text = 0, a = 1;
    if (argc > 1 && strcmp(argv[1], "-t") == 0) { text = 1; a = 2; }
    if (!text) {
        int r = gui_main(argc > a ? argv[a] : NULL);
        if (r == 0) return 0;
    }
    return tree_main(argc - (a - 1), argv + (a - 1));
}
