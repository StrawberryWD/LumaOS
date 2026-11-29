/* user/programs/help.c - DAY77f: `help.sw` —— "Help" 窗口（文字来自内核 SYS_SYSINFO，见 user/include/textview.h） */
#include "../include/textview.h"
int main(int argc, char **argv) { (void)argc; (void)argv; return textview_run("Help", 2, 520, 340); }
