/* kernel/gui/userwin.h - DAY77d: 用户程序的窗口
 *
 * 原理
 * ----
 * GUI 里已经有一种现成的“真窗口”——模态窗口（write 编辑器用的）：标题栏、拖动、最大化/最小化、[x]、
 * 画在最上层，由一个被阻塞的拥有者通过 gui_modal_pump() 驱动。用户窗口直接复用它，不另造窗口管理器：
 *
 *   程序                          内核
 *   win_open(title,&size)   -->   gui_modal_open() + 一块 size.w × size.h 的 8bpp 画布（g_canvas）
 *   win_rect/win_text/...   -->   只改画布，不碰屏幕
 *   win_event(&ev, 0)       -->   循环 { 取键盘 / 事件队列；没有就 gui_modal_pump() 重绘一帧 }，有事件就返回
 *   （每帧）                      窗口的 draw 回调把画布 vga_blit8 贴到客户区
 *   win_close() / 程序结束  -->   gui_modal_close()
 *
 * 事件
 * ----
 *   键盘：keyboard_read() 的码，和 TERM_RAW 模式一样（普通字符是 ASCII，方向键/功能键 >= 0x80）。
 *   鼠标：模态窗口的 modal_mouse() 把客户区里的按下/松开/移动通过钩子送来（坐标相对客户区左上角；
 *         左键按下后拖动期间一直送，哪怕移出客户区）。这里把按键状态的变化翻译成 MOUSE_DOWN / MOUSE_UP / MOUSE_MOVE。
 *   滚轮：gui_modal_pump() 里取。
 *   关闭：用户点标题栏的 [x] -> WE_CLOSE（窗口不会自己消失，由程序决定退出——这样程序还能先问“要保存吗”）。
 *   队列 64 项，满了丢新的；连续的 MOVE 合并成最新一个。
 *
 * DAY78a（多窗口）：上面“借用模态窗口”的做法换掉了。window1.c 里有一组非模态用户窗口（UW_MAX = 6，各有标题栏 / 拖动 / 最大化 /
 * 最小化成底部标签 / 叠放顺序 / 焦点），每个用户程序（进程）最多开一个；画布和事件队列按进程放在 userwin.c 的槽里。
 * 几个程序同时开窗口靠 Day 77 的协作式进程：win_event 在没有事件时先画一帧，再 proc_yield() 让别的进程跑。
 * 键盘送给焦点窗口（最上面没最小化的），鼠标送给鼠标下面的窗口，Ctrl+C 杀焦点窗口的程序。
 * 启动：explorer 用 fork+execv（不再 wait，用 wait_nohang 收尸）；Dock/菜单在有程序在跑时用 proc_spawn()（内核里的 fork+exec）。
 *
 * 限制：每个程序一个窗口，满 6 个窗口后 win_open 返回 -EBUSY（write 编辑器开着时也是）；窗口属于打开它的进程，
 * 别的进程（fork 出来的子进程）调用返回 -EBADF；程序结束 / exec 时自动关闭；文本模式 -ENODEV。用户窗口画在内置窗口（终端、设置）之上。
 * 画布最大 1280×720（和最大分辨率一样大）。颜色是调色板下标：0~15 经典 16 色，16 以上是主题色（见 gui.h 的 COL_*）。
 */
#ifndef LUMA_USERWIN_H
#define LUMA_USERWIN_H
#include <stdint.h>

int32_t userwin_open(uint32_t utitle, uint32_t usize);
int32_t userwin_close(void);
int32_t userwin_draw(uint32_t udraw);
int32_t userwin_event(uint32_t uev, uint32_t flags);
void    userwin_reset(void);        /* 程序开始/结束/exec 时调用：当前进程开着窗口就关掉 */

#endif
