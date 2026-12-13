/* user/programs/zhdemo.c - DAY95: Chinese text in a user window (24-dot font via win_text24).
 *   zhdemo.sw
 * 显示几行中文/英文混排的 UTF-8 文字，窗口大小变化时重画；Esc / [x] 退出。 */
#include "../include/luma.h"

static void draw(int w, int h)
{
    win_clear(WC_SETTINGS_BG);
    win_text24(12, 10, WC_TEXT, "你好，LumaOS！");
    win_text24(12, 40, WC_ACCENT, "中文桌面、汉字显示");
    win_text24(12, 70, WC_TEXT, "ABC abc 0123 中英文混排");
    win_text24(12, 100, WC_TEXT2, "窗口、菜单、终端都将支持");
    win_text24(12, 130, WC_TEXT, "缺字示例：\xE9\xBE\xA5X");          /* U+9FA5 不在 GB2312：空心框 */
    win_text24(12, 160, WC_ACCENT, "Hello 你好 / 繁體：視窗、漢字");   /* 繁体字在 zh-CN 字库里是空心框，`lang zh-TW` 后正常（简体则反过来） */
    win_text(12, h - 14, WC_TEXT2, "24-dot font, GB2312 + ASCII");
    (void)w;
    win_present();
}

int main(int argc, char **argv)
{
    int w = 380, h = 220; (void)argc; (void)argv;
    if (win_open(argc > 1 ? (argv[1][0] == '-' && argv[1][1] == 'l' ? "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW" : argv[1]) : "中文显示 Chinese text", &w, &h) != 0) return 1;   /* DAY98c: optional title (clipping test) */
    draw(w, h);
    luma_wevent_t ev;
    while (win_event(&ev, 0) == 1) {
        if (ev.type == WE_CLOSE) break;
        if (ev.type == WE_KEY && ev.a == KEY_ESC) break;
        if (ev.type == WE_RESIZE) { w = ev.a; h = ev.b; }
        draw(w, h);
    }
    win_close();
    return 0;
}
