/* 공용 선언 - 동영상 다운로더 + 화면 캡처 */
#ifndef APP_H
#define APP_H

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <commctrl.h>
#include <wchar.h>
#include <stdlib.h>
#include <string.h>

#define APP_VERSION L"1.1.0"

/* ---- main.c ---- */
extern HWND g_main;
extern HINSTANCE g_inst;
extern wchar_t g_base[1024];     /* exe 가 있는 폴더 */
extern wchar_t g_capdir[1100];   /* 캡처 저장 폴더 (g_base\captures) */

int dpi_for_window(HWND hwnd);
HFONT ui_font_for_dpi(int dpi);
int scale_px(int v, int dpi);
void apply_font(HWND parent, HFONT font);       /* parent 의 모든 자식에 글꼴 적용 */
void log_line(const wchar_t *line);             /* UI 스레드 전용 */
void set_status(const wchar_t *s);              /* UI 스레드 전용 */
wchar_t *wdup(const wchar_t *s);
BOOL clipboard_set_text(HWND owner, const wchar_t *text);
BOOL clipboard_set_bitmap(HWND owner, HBITMAP hbm);

/* ---- gdip.c ---- */
BOOL gdip_init(void);
BOOL gdip_save_png(HBITMAP hbm, const wchar_t *path);
HBITMAP gdip_load_hbitmap(const wchar_t *path, int *w, int *h);
HBITMAP gdip_make_thumb(const wchar_t *path, int tw, int th, int *ow, int *oh);
/* 32비트 BGRA 픽셀을 malloc 으로 돌려줌. 가로·세로 2배가 max_dim 이하면 2배로 키움 */
BYTE *gdip_load_bgra(const wchar_t *path, int max_dim, int *w, int *h);

/* ---- capture.c ---- */
void capture_region_start(BOOL hide_own_windows);
BOOL capture_is_active(void);

/* ---- caplist.c ---- */
void caplist_show(void);
void caplist_notify_new(void);
HWND caplist_hwnd(void);

/* ---- ocr.c ---- */
/* 성공하면 malloc 된 텍스트, 실패하면 NULL 을 돌려주고 err 에 이유를 적음 */
wchar_t *ocr_file(const wchar_t *path, wchar_t *err, int errcch);

/* ---- texthist.c ---- */
void texthist_on_clipboard_update(void);
void texthist_show(HWND prev_foreground);
int texthist_count(void);

#endif
