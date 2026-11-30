/* user/programs/info.c - DAY77f: `info.sw` —— "About LumaOS" 窗口（文字来自内核 SYS_SYSINFO，见 user/include/textview.h） */
#include "../include/textview.h"
int main(int argc, char **argv) { (void)argc; (void)argv; return textview_run("About LumaOS", 1, 470, 330); }
