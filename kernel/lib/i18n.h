/* kernel/lib/i18n.h - DAY97: UI strings in Chinese. English is the key; when the UI language is Chinese (`ui zh`, default English) the
 * built-in title bars / menus / dock tooltips show the translation in the ACTIVE charset (zh-CN: Simplified, zh-TW: Traditional; `lang`). */
#ifndef LUMA_I18N_H
#define LUMA_I18N_H
int         ui_set_lang(int zh);                 /* 0 = English, 1 = Chinese; -1 if the CJK font is not loaded */
int         ui_is_zh(void);
const char *ui_tr(const char *en);               /* exact match, or "<key> <rest>" (e.g. "Terminal 2"); unknown -> the input; result valid until 8 more calls */
#endif
