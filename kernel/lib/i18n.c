/* kernel/lib/i18n.c - DAY97: see i18n.h. */
#include "i18n.h"
#include "font24.h"
#include "string.h"

static int g_zh = 1;                      /* DAY102: Chinese by default (effective once the CJK font is loaded; `ui en` switches back) */
typedef struct { const char *en, *sc, *tc; } tr_t;
static const tr_t g_tr[] = {
    { "Terminal",         "终端",           "終端" },
    { "Files",            "文件",           "檔案" },
    { "Text Editor",      "文本编辑器",     "文字編輯器" },
    { "Info",             "信息",           "資訊" },
    { "Settings",         "设置",           "設定" },
    { "Explorer",         "资源管理器",     "檔案總管" },
    { "Textpad",          "记事本",         "記事本" },
    { "About LumaOS",     "关于 LumaOS",    "關於 LumaOS" },
    { "System Settings",  "系统设置",       "系統設定" },
    { "Install LumaOS...", "安装 LumaOS…",  "安裝 LumaOS…" },
    { "LumaOS Setup",     "LumaOS 安装程序", "LumaOS 安裝程式" },
    { "Shut Down",        "关机",           "關機" },
    { "Restart",          "重新启动",       "重新啟動" },
    { "New Terminal",     "新建终端",       "新增終端" },
    { "Minimize",         "最小化",         "最小化" },
    { "Zoom",             "缩放",           "縮放" },
    { "Close Window",     "关闭窗口",       "關閉視窗" },
    { "Help",             "帮助",           "說明" },
    { "Version",          "版本",           "版本" },
    { "Desktop",          "桌面",           "桌面" },
    /* DAY102: Settings window labels */
    { "Theme:",            "主题：",           "主題：" },
    { "Light",             "浅色",             "淺色" },
    { "Dark",              "深色",             "深色" },
    { "Dock:",             "停靠栏：",         "停靠列：" },
    { "Left",              "左",               "左" },
    { "Down",              "下",               "下" },
    { "Right",             "右",               "右" },
    { "Hide",              "隐藏",             "隱藏" },
    { "Show Desktop Icons:", "显示桌面图标：", "顯示桌面圖示：" },
    { "Window Opacity Sim:", "窗口透明度模拟：", "視窗透明度模擬：" },
    { "Resolution:",       "分辨率：",         "解析度：" },
    { "Open Windows:",     "打开的窗口：",     "開啟的視窗：" },
    { "Language:",         "语言：",           "語言：" },
};
#define N_TR ((int)(sizeof g_tr / sizeof g_tr[0]))

int ui_set_lang(int zh) { if (zh && !font24_ready()) return -1; g_zh = zh ? 1 : 0; return 0; }
int ui_is_zh(void) { return g_zh && font24_ready(); }

const char *ui_tr(const char *en)
{
    static char ring[8][64]; static int slot;
    if (!ui_is_zh()) return en;
    int tw = !strcmp(font24_charset(), "zh-TW");
    for (int i = 0; i < N_TR; i++) {
        size_t l = strlen(g_tr[i].en);
        if (strncmp(en, g_tr[i].en, l) != 0 || (en[l] && en[l] != ' ')) continue;
        const char *t = tw ? g_tr[i].tc : g_tr[i].sc;
        if (!en[l]) return t;
        char *o = ring[slot++ & 7]; size_t n = strlen(t);          /* translated key + the rest ("Terminal 2" -> "终端 2") */
        if (n + strlen(en + l) + 1 > 64) return t;
        memcpy(o, t, n); strcpy(o + n, en + l);
        return o;
    }
    return en;
}
