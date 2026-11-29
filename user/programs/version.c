/* user/programs/version.c - DAY77f: `version.sw` —— "Version" 窗口（文字来自内核 SYS_SYSINFO，见 user/include/textview.h） */
#include "../include/textview.h"
int main(int argc, char **argv) { (void)argc; (void)argv; return textview_run("Version", 0, 380, 200); }
