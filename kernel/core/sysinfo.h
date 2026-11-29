/* kernel/core/sysinfo.h - DAY77f: 系统说明文字（version / info / help）的生成器，见 sysinfo.c */
#ifndef LUMA_SYSINFO_H
#define LUMA_SYSINFO_H
#include <stddef.h>
#define SYSINFO_VERSION 0
#define SYSINFO_INFO    1
#define SYSINFO_HELP    2
int sysinfo_text(int what, char *buf, size_t size);   /* 返回字节数（不含结尾 0），what 非法 -1 */
#endif
