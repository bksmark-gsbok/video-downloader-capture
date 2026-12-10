/*
 * 동영상 다운로더 + 화면 캡처 - 작은 Windows GUI
 *
 * [동영상] yt-dlp.exe 를 감싸서 YouTube / Facebook 등의 동영상을 받습니다.
 *   같은 폴더에 yt-dlp.exe 가 있어야 합니다.
 *   같은 폴더의 ffmpeg\\ 폴더(또는 ffmpeg.exe)와 deno.exe 가 있으면 우선 사용합니다.
 *   받은 파일은 저장 위치(기본: 다운로드\\VideoDownloader) 아래 videos 폴더에 저장됩니다.
 * [캡처] 영역 캡처, 캡처 목록(골라서 복사), 글자 추출(OCR), 복사한 텍스트 기록.
 *   캡처는 저장 위치 아래 captures 폴더에 저장됩니다.
 *   저장 위치는 [저장 위치 변경] 으로 바꿀 수 있고, 고른 폴더는 레지스트리
 *   HKCU\\Software\\VideoDownloaderLocal 의 DataDir 값에 기억합니다.
 *
 * 빌드: x86_64-w64-mingw32-gcc (build.sh 참고)
 */
#include "app.h"
#include <shlobj.h>

#define APP_TITLE   L"동영상 다운로더 · 화면 캡처"
#define APP_CLASS   L"VideoDownloaderMainWnd"
#define LOG_NAME    L"video_downloader.log"

#define IDC_URL     101
#define IDC_PASTE   102
#define IDC_DOWN    103
#define IDC_STOP    104
#define IDC_OPEN    105
#define IDC_UPDATE  106
#define IDC_LOG     107
#define IDC_STATUS  108
#define IDC_LABEL   109
#define IDC_CAP_LABEL 110
#define IDC_CAPTURE 111
#define IDC_CAPLIST 112
#define IDC_TEXTHIST 113
#define IDC_CAPDIR  114
#define IDC_DATADIR 115

#define SETTINGS_KEY L"Software\\VideoDownloaderLocal"
#define SETTINGS_DATADIR L"DataDir"

#define HK_CAPTURE  1
#define HK_CAPLIST  2
#define HK_TEXTHIST 3
#define SINGLE_MUTEX L"Local\\VideoDownloaderLocal_SingleInstance"

#define WM_APP_LOG    (WM_APP + 1)   /* lParam: malloc'd wchar_t*, wParam: LOGF_* */
#define WM_APP_STATUS (WM_APP + 2)   /* lParam: malloc'd wchar_t* */
#define WM_APP_DONE   (WM_APP + 3)   /* wParam: 실패 건수, lParam: Job* */

#define LOGF_UI   1
#define LOGF_FILE 2

enum { JOB_DIAG = 1, JOB_DOWNLOAD, JOB_UPDATE };

typedef struct {
    int kind;
    int count;
    wchar_t **cmds;
    int stopped;
} Job;

/* ---- 전역 ---- */
HWND g_main;
HINSTANCE g_inst;
wchar_t g_base[1024];             /* exe 가 있는 폴더 (끝에 \ 없음) */
wchar_t g_capdir[1100];           /* 캡처 저장 폴더 */
static HWND g_label, g_url, g_paste, g_down, g_stop, g_open, g_update, g_log, g_status, g_datadir_btn;
static HWND g_cap_label, g_capture, g_caplist, g_texthist, g_capdir_btn;
static HFONT g_font;
static int g_dpi = 96;
static wchar_t g_ytdlp[1100];
static wchar_t g_datadir[1024];    /* 저장 위치 (videos, captures 의 부모 폴더) */
static wchar_t g_outdir[1100];
static wchar_t g_ffmpeg[1100];      /* <폴더>\\ffmpeg.exe */
static wchar_t g_ffdir[1100];       /* <폴더>\\ffmpeg (함께 배포되는 ffmpeg 폴더) */
static wchar_t g_ffdir_exe[1200];   /* <폴더>\\ffmpeg\\ffmpeg.exe */
static wchar_t g_deno[1100];
static HANDLE g_logfile = INVALID_HANDLE_VALUE;
static HANDLE g_job = NULL;
static HANDLE g_proc = NULL;          /* 실행 중인 yt-dlp 프로세스 (g_cs 로 보호) */
static CRITICAL_SECTION g_cs;
static volatile LONG g_running = 0;
static volatile LONG g_stop_req = 0;
static volatile LONG g_diag_ffmpeg = 0, g_diag_js = 0, g_diag_ver = 0;

static int S(int v) { return MulDiv(v, g_dpi, 96); }
int scale_px(int v, int dpi) { return MulDiv(v, dpi, 96); }

/* ---- DPI (모니터마다 배율이 달라도 선명하게) ---- */
typedef UINT (WINAPI *GetDpiForWindow_t)(HWND);
typedef BOOL (WINAPI *SpiForDpi_t)(UINT, UINT, PVOID, UINT, UINT);
static GetDpiForWindow_t pGetDpiForWindow;
static SpiForDpi_t pSpiForDpi;

static int system_dpi(void) {
    HDC dc = GetDC(NULL);
    int d = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);
    return d > 0 ? d : 96;
}

int dpi_for_window(HWND hwnd) {
    if (pGetDpiForWindow && hwnd) {
        UINT d = pGetDpiForWindow(hwnd);
        if (d) return (int)d;
    }
    return system_dpi();
}

HFONT ui_font_for_dpi(int dpi) {
    NONCLIENTMETRICSW ncm;
    ZeroMemory(&ncm, sizeof(ncm));
    ncm.cbSize = sizeof(ncm);
    if (pSpiForDpi && pSpiForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, (UINT)dpi))
        return CreateFontIndirectW(&ncm.lfMessageFont);
    ZeroMemory(&ncm, sizeof(ncm));
    ncm.cbSize = sizeof(ncm);
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
        ncm.lfMessageFont.lfHeight = MulDiv(ncm.lfMessageFont.lfHeight, dpi, system_dpi());
        return CreateFontIndirectW(&ncm.lfMessageFont);
    }
    return (HFONT)GetStockObject(DEFAULT_GUI_FONT);
}

static BOOL CALLBACK set_font_cb(HWND child, LPARAM lp) {
    SendMessageW(child, WM_SETFONT, (WPARAM)lp, TRUE);
    return TRUE;
}
void apply_font(HWND parent, HFONT font) { EnumChildWindows(parent, set_font_cb, (LPARAM)font); }

/* ---- 클립보드 ---- */
static BOOL open_clipboard_retry(HWND owner) {
    int i;
    for (i = 0; i < 8; i++) {
        if (OpenClipboard(owner)) return TRUE;
        Sleep(25);
    }
    return FALSE;
}

BOOL clipboard_set_text(HWND owner, const wchar_t *text) {
    size_t bytes = (wcslen(text) + 1) * sizeof(wchar_t);
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!g) return FALSE;
    void *p = GlobalLock(g);
    if (!p) { GlobalFree(g); return FALSE; }
    memcpy(p, text, bytes);
    GlobalUnlock(g);
    if (!open_clipboard_retry(owner)) { GlobalFree(g); return FALSE; }
    EmptyClipboard();
    BOOL ok = SetClipboardData(CF_UNICODETEXT, g) != NULL;
    CloseClipboard();
    if (!ok) GlobalFree(g);
    return ok;
}

/* 비트맵을 24비트 DIB 로 클립보드에 올림 (hbm 은 DC 에 선택되어 있지 않아야 함) */
BOOL clipboard_set_bitmap(HWND owner, HBITMAP hbm) {
    BITMAP bm;
    if (!GetObjectW(hbm, sizeof(bm), &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0) return FALSE;
    int w = bm.bmWidth, h = bm.bmHeight;
    SIZE_T stride = (((SIZE_T)w * 3) + 3) & ~(SIZE_T)3;
    SIZE_T total = sizeof(BITMAPINFOHEADER) + stride * h;
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, total);
    if (!g) return FALSE;
    BITMAPINFOHEADER *bi = (BITMAPINFOHEADER *)GlobalLock(g);
    if (!bi) { GlobalFree(g); return FALSE; }
    ZeroMemory(bi, sizeof(*bi));
    bi->biSize = sizeof(*bi);
    bi->biWidth = w;
    bi->biHeight = h;
    bi->biPlanes = 1;
    bi->biBitCount = 24;
    bi->biCompression = BI_RGB;
    bi->biSizeImage = (DWORD)(stride * h);
    HDC dc = GetDC(NULL);
    int lines = GetDIBits(dc, hbm, 0, h, (BYTE *)(bi + 1), (BITMAPINFO *)bi, DIB_RGB_COLORS);
    ReleaseDC(NULL, dc);
    GlobalUnlock(g);
    if (lines != h) { GlobalFree(g); return FALSE; }
    if (!open_clipboard_retry(owner)) { GlobalFree(g); return FALSE; }
    EmptyClipboard();
    BOOL ok = SetClipboardData(CF_DIB, g) != NULL;
    CloseClipboard();
    if (!ok) GlobalFree(g);
    return ok;
}

/* ---- 문자열 빌더 ---- */
typedef struct { wchar_t *p; size_t len, cap; } SB;

static void sb_need(SB *sb, size_t extra) {
    if (sb->len + extra + 1 > sb->cap) {
        size_t ncap = (sb->cap ? sb->cap * 2 : 256);
        while (ncap < sb->len + extra + 1) ncap *= 2;
        sb->p = (wchar_t *)realloc(sb->p, ncap * sizeof(wchar_t));
        sb->cap = ncap;
    }
}
static void sb_putc(SB *sb, wchar_t c) { sb_need(sb, 1); sb->p[sb->len++] = c; sb->p[sb->len] = 0; }
static void sb_puts(SB *sb, const wchar_t *s) { while (*s) sb_putc(sb, *s++); }

/* Windows 명령줄 규칙(CommandLineToArgvW)에 맞춰 인자 하나를 따옴표로 감싸 추가 */
static void sb_arg(SB *sb, const wchar_t *a) {
    size_t bs = 0, i;
    if (sb->len) sb_putc(sb, L' ');
    sb_putc(sb, L'"');
    for (;; a++) {
        if (*a == L'\\') { bs++; continue; }
        if (*a == L'"') {
            for (i = 0; i < bs * 2 + 1; i++) sb_putc(sb, L'\\');
            sb_putc(sb, L'"');
        } else if (*a == 0) {
            for (i = 0; i < bs * 2; i++) sb_putc(sb, L'\\');
            break;
        } else {
            for (i = 0; i < bs; i++) sb_putc(sb, L'\\');
            sb_putc(sb, *a);
        }
        bs = 0;
    }
    sb_putc(sb, L'"');
}

wchar_t *wdup(const wchar_t *s) {
    size_t n = wcslen(s) + 1;
    wchar_t *p = (wchar_t *)malloc(n * sizeof(wchar_t));
    memcpy(p, s, n * sizeof(wchar_t));
    return p;
}

static BOOL file_exists(const wchar_t *path) {
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* ---- 로그 ---- */
static void logfile_write(const wchar_t *line) {
    if (g_logfile == INVALID_HANDLE_VALUE) return;
    int n = WideCharToMultiByte(CP_UTF8, 0, line, -1, NULL, 0, NULL, NULL);
    if (n <= 0) return;
    char *buf = (char *)malloc(n + 2);
    WideCharToMultiByte(CP_UTF8, 0, line, -1, buf, n, NULL, NULL);
    buf[n - 1] = '\r'; buf[n] = '\n';
    DWORD wr;
    WriteFile(g_logfile, buf, n + 1, &wr, NULL);
    free(buf);
}

static void ui_append(const wchar_t *line) {
    int n = GetWindowTextLengthW(g_log);
    SendMessageW(g_log, EM_SETSEL, n, n);
    SendMessageW(g_log, EM_REPLACESEL, FALSE, (LPARAM)line);
    SendMessageW(g_log, EM_REPLACESEL, FALSE, (LPARAM)L"\r\n");
    SendMessageW(g_log, EM_SCROLLCARET, 0, 0);
}

/* UI 스레드에서만 호출 */
void log_line(const wchar_t *line) {
    ui_append(line);
    logfile_write(line);
}

void set_status(const wchar_t *s) { if (g_status) SetWindowTextW(g_status, s); }

/* 작업 스레드에서 호출 */
static void post_log(const wchar_t *line, int flags) {
    PostMessageW(g_main, WM_APP_LOG, (WPARAM)flags, (LPARAM)wdup(line));
}
static void post_status(const wchar_t *line) {
    PostMessageW(g_main, WM_APP_STATUS, 0, (LPARAM)wdup(line));
}

/* ---- yt-dlp 출력 한 줄 처리 (작업 스레드) ---- */
static BOOL starts_with(const wchar_t *s, const wchar_t *pre) {
    return wcsncmp(s, pre, wcslen(pre)) == 0;
}

static void handle_line(const char *bytes, int len, int kind) {
    while (len > 0 && (bytes[len - 1] == '\r' || bytes[len - 1] == '\n')) len--;
    if (len <= 0) return;
    int wn = MultiByteToWideChar(CP_UTF8, 0, bytes, len, NULL, 0);
    if (wn <= 0) return;
    wchar_t *w = (wchar_t *)malloc((wn + 1) * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, bytes, len, w, wn);
    w[wn] = 0;

    if (kind == JOB_DIAG) {
        SB sb = {0};
        if (starts_with(w, L"[debug] yt-dlp version ")) {
            sb_puts(&sb, L"  yt-dlp 버전: ");
            sb_puts(&sb, w + wcslen(L"[debug] yt-dlp version "));
            InterlockedExchange(&g_diag_ver, 1);
        } else if (starts_with(w, L"[debug] exe versions: ")) {
            const wchar_t *v = w + wcslen(L"[debug] exe versions: ");
            sb_puts(&sb, L"  변환 도구(ffmpeg): ");
            sb_puts(&sb, v);
            if (StrStrIW(v, L"ffmpeg")) InterlockedExchange(&g_diag_ffmpeg, 1);
        } else if (starts_with(w, L"[debug] JS runtimes: ")) {
            const wchar_t *v = w + wcslen(L"[debug] JS runtimes: ");
            sb_puts(&sb, L"  JavaScript 런타임(유튜브용): ");
            sb_puts(&sb, v);
            if (!StrStrIW(v, L"none")) InterlockedExchange(&g_diag_js, 1);
        }
        if (sb.p) { post_log(sb.p, LOGF_UI); free(sb.p); }
        /* 원문은 [debug] 줄만 파일에 남김 (Proxy map 같은 긴 줄은 제외) */
        if (starts_with(w, L"[debug] ") && !starts_with(w, L"[debug] Proxy map"))
            post_log(w, LOGF_FILE);
        free(w);
        return;
    }

    /* 진행률 줄은 상태 표시줄에만 */
    if (starts_with(w, L"[download]") && wcschr(w, L'%') && wcsstr(w, L"ETA")) {
        post_status(w);
    } else {
        post_log(w, LOGF_UI | LOGF_FILE);
    }
    free(w);
}

/* ---- 프로세스 실행 (작업 스레드) ---- */
static DWORD run_one(wchar_t *cmdline, int kind) {
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE rd = NULL, wr = NULL, nul = INVALID_HANDLE_VALUE;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return (DWORD)-1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = (nul != INVALID_HANDLE_VALUE) ? nul : NULL;

    BOOL ok = CreateProcessW(NULL, cmdline, NULL, NULL, TRUE,
                             CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, g_base, &si, &pi);
    CloseHandle(wr);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) {
        DWORD e = GetLastError();
        wchar_t msg[256];
        swprintf(msg, 256, L"[오류] yt-dlp.exe 를 실행하지 못했습니다. (Windows 오류 코드 %lu)", (unsigned long)e);
        post_log(msg, LOGF_UI | LOGF_FILE);
        CloseHandle(rd);
        return (DWORD)-1;
    }
    if (g_job) AssignProcessToJobObject(g_job, pi.hProcess);
    EnterCriticalSection(&g_cs);
    g_proc = pi.hProcess;
    LeaveCriticalSection(&g_cs);
    ResumeThread(pi.hThread);

    char buf[4096];
    char *acc = NULL;
    size_t acc_len = 0, acc_cap = 0;
    DWORD got;
    while (ReadFile(rd, buf, sizeof(buf), &got, NULL) && got > 0) {
        if (acc_len + got + 1 > acc_cap) {
            acc_cap = (acc_len + got + 1) * 2;
            acc = (char *)realloc(acc, acc_cap);
        }
        memcpy(acc + acc_len, buf, got);
        acc_len += got;
        size_t start = 0, i;
        for (i = 0; i < acc_len; i++) {
            if (acc[i] == '\n') {
                handle_line(acc + start, (int)(i - start), kind);
                start = i + 1;
            }
        }
        if (start > 0) {
            memmove(acc, acc + start, acc_len - start);
            acc_len -= start;
        }
    }
    if (acc_len > 0) handle_line(acc, (int)acc_len, kind);
    free(acc);
    CloseHandle(rd);

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = (DWORD)-1;
    GetExitCodeProcess(pi.hProcess, &code);
    EnterCriticalSection(&g_cs);
    g_proc = NULL;
    LeaveCriticalSection(&g_cs);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code;
}

static DWORD WINAPI worker(LPVOID param) {
    Job *job = (Job *)param;
    int failed = 0, i;
    for (i = 0; i < job->count; i++) {
        if (InterlockedCompareExchange(&g_stop_req, 0, 0)) { job->stopped = 1; break; }
        if (job->kind == JOB_DOWNLOAD && job->count > 1) {
            wchar_t msg[64];
            swprintf(msg, 64, L"── %d / %d 번째 ──", i + 1, job->count);
            post_log(msg, LOGF_UI | LOGF_FILE);
        }
        DWORD code = run_one(job->cmds[i], job->kind);
        if (InterlockedCompareExchange(&g_stop_req, 0, 0)) { job->stopped = 1; break; }
        if (code != 0 && job->kind != JOB_DIAG) failed++;
    }
    PostMessageW(g_main, WM_APP_DONE, (WPARAM)failed, (LPARAM)job);
    return 0;
}

static void job_free(Job *job) {
    int i;
    for (i = 0; i < job->count; i++) free(job->cmds[i]);
    free(job->cmds);
    free(job);
}

static void kill_running(void) {
    InterlockedExchange(&g_stop_req, 1);
    if (g_job) TerminateJobObject(g_job, 1);
    EnterCriticalSection(&g_cs);
    if (g_proc) TerminateProcess(g_proc, 1);
    LeaveCriticalSection(&g_cs);
}

static void set_busy(BOOL busy) {
    EnableWindow(g_down, !busy);
    EnableWindow(g_update, !busy);
    EnableWindow(g_datadir_btn, !busy);
    EnableWindow(g_stop, busy);
    HWND f = GetFocus();
    if (f && !IsWindowEnabled(f)) SetFocus(g_url);
}

static BOOL start_job(Job *job) {
    if (InterlockedCompareExchange(&g_running, 1, 0) != 0) { job_free(job); return FALSE; }
    InterlockedExchange(&g_stop_req, 0);
    set_busy(TRUE);
    HANDLE th = CreateThread(NULL, 0, worker, job, 0, NULL);
    if (!th) {
        InterlockedExchange(&g_running, 0);
        set_busy(FALSE);
        job_free(job);
        return FALSE;
    }
    CloseHandle(th);
    return TRUE;
}

/* 모든 yt-dlp 호출에 공통으로 붙는 인자 */
static void common_args(SB *sb) {
    sb_arg(sb, g_ytdlp);
    sb_arg(sb, L"--encoding"); sb_arg(sb, L"utf-8");
    /* 유튜브용 JavaScript 런타임: deno 는 기본 활성, node 도 있으면 쓰도록 추가 */
    sb_arg(sb, L"--js-runtimes"); sb_arg(sb, L"node");
    if (file_exists(g_deno)) {
        SB d = {0};
        sb_puts(&d, L"deno:"); sb_puts(&d, g_deno);
        sb_arg(sb, L"--js-runtimes"); sb_arg(sb, d.p);
        free(d.p);
    }
    /* 함께 배포된 ffmpeg 폴더가 있으면 그것을, 없으면 같은 폴더의 ffmpeg.exe 를 사용 (둘 다 없으면 PATH) */
    if (file_exists(g_ffdir_exe)) { sb_arg(sb, L"--ffmpeg-location"); sb_arg(sb, g_ffdir); }
    else if (file_exists(g_ffmpeg)) { sb_arg(sb, L"--ffmpeg-location"); sb_arg(sb, g_base); }
}

static void start_diag(void) {
    Job *job = (Job *)calloc(1, sizeof(Job));
    SB sb = {0};
    common_args(&sb);
    sb_arg(&sb, L"-v");
    job->kind = JOB_DIAG;
    job->count = 1;
    job->cmds = (wchar_t **)malloc(sizeof(wchar_t *));
    job->cmds[0] = sb.p;
    log_line(L"[준비] 구성 요소를 확인하는 중입니다...");
    set_status(L"준비 중...");
    start_job(job);
}

static void start_update(void) {
    Job *job = (Job *)calloc(1, sizeof(Job));
    SB sb = {0};
    sb_arg(&sb, g_ytdlp);
    sb_arg(&sb, L"--encoding"); sb_arg(&sb, L"utf-8");
    sb_arg(&sb, L"-U");
    job->kind = JOB_UPDATE;
    job->count = 1;
    job->cmds = (wchar_t **)malloc(sizeof(wchar_t *));
    job->cmds[0] = sb.p;
    log_line(L"");
    log_line(L"[업데이트] yt-dlp 최신 버전을 확인합니다...");
    set_status(L"업데이트 확인 중...");
    start_job(job);
}

static void start_download(void) {
    int n = GetWindowTextLengthW(g_url);
    wchar_t *text = (wchar_t *)malloc((n + 2) * sizeof(wchar_t));
    GetWindowTextW(g_url, text, n + 1);
    text[n] = 0;

    Job *job = (Job *)calloc(1, sizeof(Job));
    job->kind = JOB_DOWNLOAD;
    int cap = 8;
    job->cmds = (wchar_t **)malloc(cap * sizeof(wchar_t *));

    /* 공백/줄바꿈/따옴표로 구분된 주소를 하나씩 꺼냄 */
    wchar_t *cur = text;
    for (;;) {
        while (*cur && wcschr(L" \t\r\n\"", *cur)) cur++;
        if (!*cur) break;
        wchar_t *tok = cur;
        while (*cur && !wcschr(L" \t\r\n\"", *cur)) cur++;
        if (*cur) *cur++ = 0;
        {
            SB sb = {0};
            BOOL fb = StrStrIW(tok, L"facebook.com") || StrStrIW(tok, L"fb.watch") || StrStrIW(tok, L"fb.com");
            common_args(&sb);
            sb_arg(&sb, L"--newline");
            sb_arg(&sb, L"--no-playlist");
            sb_arg(&sb, L"--windows-filenames");
            sb_arg(&sb, L"-t"); sb_arg(&sb, L"mp4");
            sb_arg(&sb, L"-P"); sb_arg(&sb, g_outdir);
            sb_arg(&sb, L"-o");
            /* 페이스북은 제목에 조회수 등이 섞여 나오므로 게시자_날짜_ID 로 저장 */
            sb_arg(&sb, fb ? L"%(uploader|Facebook).40s_%(upload_date|nodate)s_%(id)s.%(ext)s"
                           : L"%(title).80s [%(id)s].%(ext)s");
            sb_arg(&sb, tok);
            if (job->count == cap) {
                cap *= 2;
                job->cmds = (wchar_t **)realloc(job->cmds, cap * sizeof(wchar_t *));
            }
            job->cmds[job->count++] = sb.p;
        }
    }
    free(text);

    if (job->count == 0) {
        job_free(job);
        set_status(L"동영상 주소를 먼저 입력해 주세요.");
        SetFocus(g_url);
        return;
    }
    if (!file_exists(g_ytdlp)) {
        job_free(job);
        log_line(L"[오류] yt-dlp.exe 가 이 프로그램과 같은 폴더에 없습니다.");
        return;
    }
    CreateDirectoryW(g_outdir, NULL);
    wchar_t msg[64];
    swprintf(msg, 64, L"[다운로드] %d건을 받습니다.", job->count);
    log_line(L"");
    log_line(msg);
    set_status(L"다운로드 중...");
    start_job(job);
}

static void do_paste(void) {
    if (!OpenClipboard(g_main)) return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t *clip = (const wchar_t *)GlobalLock(h);
        if (clip) {
            SB sb = {0};
            int n = GetWindowTextLengthW(g_url);
            if (n > 0) {
                wchar_t *cur = (wchar_t *)malloc((n + 2) * sizeof(wchar_t));
                GetWindowTextW(g_url, cur, n + 1);
                sb_puts(&sb, cur);
                if (n >= 1 && cur[n - 1] != L'\n') sb_puts(&sb, L"\r\n");
                free(cur);
            }
            sb_puts(&sb, clip);
            SetWindowTextW(g_url, sb.p ? sb.p : L"");
            free(sb.p);
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    int len = GetWindowTextLengthW(g_url);
    SendMessageW(g_url, EM_SETSEL, len, len);
    SetFocus(g_url);
}

static void on_done(int failed, Job *job) {
    int kind = job->kind, count = job->count, stopped = job->stopped;
    job_free(job);
    InterlockedExchange(&g_running, 0);
    set_busy(FALSE);

    if (kind == JOB_DIAG) {
        if (!g_diag_ver) {
            log_line(L"[경고] yt-dlp.exe 를 실행해 확인하지 못했습니다. 같은 폴더에 yt-dlp.exe 가 있는지 확인해 주세요.");
        } else {
            if (!g_diag_ffmpeg)
                log_line(L"[경고] ffmpeg 를 찾지 못했습니다. 영상과 음성을 합칠 수 없어 유튜브는 화질이 낮게 받아질 수 있습니다.");
            if (!g_diag_js)
                log_line(L"[경고] JavaScript 런타임(Deno 또는 Node.js 22 이상)을 찾지 못했습니다. 유튜브 다운로드가 실패하거나 일부 화질이 빠질 수 있습니다.");
        }
        log_line(L"[준비 완료] 주소를 붙여넣고 [다운로드]를 누르세요.");
        set_status(L"준비 완료");
        return;
    }
    if (stopped) {
        log_line(L"[중지] 사용자가 중지했습니다.");
        set_status(L"중지됨");
        return;
    }
    if (kind == JOB_UPDATE) {
        log_line(failed ? L"[업데이트] 실패했습니다. 위 메시지를 확인해 주세요." : L"[업데이트] 끝났습니다.");
        set_status(failed ? L"업데이트 실패" : L"업데이트 확인 완료");
        return;
    }
    wchar_t msg[160];
    if (failed == 0) {
        swprintf(msg, 160, L"[완료] %d건을 videos 폴더에 저장했습니다.", count);
        log_line(msg);
        set_status(L"완료");
        SetWindowTextW(g_url, L"");
    } else {
        swprintf(msg, 160, L"[실패] %d건 중 %d건을 받지 못했습니다. 위 메시지를 확인하고, [yt-dlp 업데이트] 후 다시 시도해 보세요.", count, failed);
        log_line(msg);
        set_status(L"일부 또는 전부 실패");
    }
}

/* ---- 저장 위치 ---- */
static const GUID FOLDERID_Downloads_ =
    { 0x374de290, 0x123f, 0x4565, { 0x91, 0x64, 0x39, 0xc4, 0x92, 0x5e, 0x46, 0x7b } };

/* 기본 저장 위치: Windows 가 알려 주는 다운로드 폴더 아래 VideoDownloader.
 * (다운로드 폴더를 다른 드라이브로 옮긴 경우도 그 위치를 따름) */
static void default_datadir(wchar_t *out, size_t cch) {
    PWSTR dl = NULL;
    if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_Downloads_, 0, NULL, &dl)) && dl) {
        swprintf(out, cch, L"%ls\\VideoDownloader", dl);
        CoTaskMemFree(dl);
        return;
    }
    if (dl) CoTaskMemFree(dl);
    wchar_t prof[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"USERPROFILE", prof, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        swprintf(out, cch, L"%ls\\Downloads\\VideoDownloader", prof);
        return;
    }
    swprintf(out, cch, L"%ls", g_base);   /* 마지막 수단: 프로그램 폴더 */
}

static BOOL load_saved_datadir(wchar_t *out, DWORD cch) {
    DWORD bytes = cch * sizeof(wchar_t);
    LSTATUS st = RegGetValueW(HKEY_CURRENT_USER, SETTINGS_KEY, SETTINGS_DATADIR,
                              RRF_RT_REG_SZ, NULL, out, &bytes);
    if (st != ERROR_SUCCESS || !out[0]) return FALSE;
    DWORD a = GetFileAttributesW(out);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static BOOL save_datadir(const wchar_t *dir) {
    return RegSetKeyValueW(HKEY_CURRENT_USER, SETTINGS_KEY, SETTINGS_DATADIR, REG_SZ, dir,
                           (DWORD)((wcslen(dir) + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}

/* 폴더를 (중간 폴더까지) 만든다. 이미 있으면 성공 */
static BOOL ensure_dir(const wchar_t *dir) {
    int rc = SHCreateDirectoryExW(NULL, dir, NULL);
    return rc == ERROR_SUCCESS || rc == ERROR_ALREADY_EXISTS || rc == ERROR_FILE_EXISTS;
}

static void apply_datadir(const wchar_t *dir) {
    wcsncpy(g_datadir, dir, 1023);
    g_datadir[1023] = 0;
    size_t n = wcslen(g_datadir);
    while (n > 3 && g_datadir[n - 1] == L'\\') g_datadir[--n] = 0;   /* 끝의 \ 제거 (D:\ 는 유지) */
    if (n > 0 && g_datadir[n - 1] == L'\\')
        swprintf(g_outdir, 1100, L"%lsvideos", g_datadir), swprintf(g_capdir, 1100, L"%lscaptures", g_datadir);
    else
        swprintf(g_outdir, 1100, L"%ls\\videos", g_datadir), swprintf(g_capdir, 1100, L"%ls\\captures", g_datadir);
}

static void choose_datadir(HWND hwnd) {
    BROWSEINFOW bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.hwndOwner = hwnd;
    bi.lpszTitle = L"동영상과 캡처를 저장할 폴더를 고르세요. 그 안에 videos, captures 폴더가 만들어집니다.";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX | BIF_VALIDATE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return;
    wchar_t dir[MAX_PATH];
    BOOL ok = SHGetPathFromIDListW(pidl, dir);
    CoTaskMemFree(pidl);
    if (!ok || !dir[0]) {
        log_line(L"[저장 위치] 이 위치는 저장 폴더로 쓸 수 없습니다. 일반 폴더를 골라 주세요.");
        return;
    }

    /* 실제로 쓸 수 있는지 videos, captures 를 만들어 확인 */
    wchar_t old[1024];
    wcscpy(old, g_datadir);
    apply_datadir(dir);
    if (!ensure_dir(g_outdir) || !ensure_dir(g_capdir)) {
        wchar_t msg[1400];
        swprintf(msg, 1400, L"[저장 위치] 이 폴더에는 저장할 수 없습니다(쓰기 권한 확인): %ls", g_datadir);
        log_line(msg);
        apply_datadir(old);
        return;
    }
    BOOL saved = save_datadir(g_datadir);
    wchar_t line[1300];
    log_line(L"");
    swprintf(line, 1300, L"[저장 위치] 바꿨습니다%ls", saved ? L"." : L". (다음 실행 때 기억하지 못할 수 있습니다)");
    log_line(line);
    swprintf(line, 1300, L"  동영상: %ls", g_outdir);
    log_line(line);
    swprintf(line, 1300, L"  캡처:   %ls", g_capdir);
    log_line(line);
    set_status(L"저장 위치를 바꿨습니다.");
    caplist_notify_new();
}

/* ---- 레이아웃 ---- */
static void layout(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    int W = rc.right, H = rc.bottom;
    int m = S(12), gap = S(8);
    int labelH = S(20), urlH = S(70), btnH = S(30), statusH = S(22);
    int y = m;
    MoveWindow(g_label, m, y, W - 2 * m, labelH, TRUE);
    y += labelH + S(2);
    MoveWindow(g_url, m, y, W - 2 * m, urlH, TRUE);
    y += urlH + gap;

    int x = m;
    int wPaste = S(100), wDown = S(120), wStop = S(80), wOpen = S(130), wUpd = S(130), wDir = S(130);
    MoveWindow(g_paste, x, y, wPaste, btnH, TRUE); x += wPaste + gap;
    MoveWindow(g_down, x, y, wDown, btnH, TRUE);   x += wDown + gap;
    MoveWindow(g_stop, x, y, wStop, btnH, TRUE);
    int xr = W - m - wUpd;
    MoveWindow(g_update, xr, y, wUpd, btnH, TRUE);
    xr -= gap + wOpen;
    MoveWindow(g_open, xr, y, wOpen, btnH, TRUE);
    xr -= gap + wDir;
    MoveWindow(g_datadir_btn, xr, y, wDir, btnH, TRUE);
    y += btnH + gap + S(4);

    /* 화면 캡처 줄 */
    MoveWindow(g_cap_label, m, y, W - 2 * m, labelH, TRUE);
    y += labelH + S(2);
    x = m;
    int wCap = S(170), wList = S(170), wHist = S(190), wCapDir = S(130);
    MoveWindow(g_capture, x, y, wCap, btnH, TRUE);   x += wCap + gap;
    MoveWindow(g_caplist, x, y, wList, btnH, TRUE);  x += wList + gap;
    MoveWindow(g_texthist, x, y, wHist, btnH, TRUE);
    MoveWindow(g_capdir_btn, W - m - wCapDir, y, wCapDir, btnH, TRUE);
    y += btnH + gap;

    int logH = H - y - gap - statusH - S(6);
    if (logH < S(40)) logH = S(40);
    MoveWindow(g_log, m, y, W - 2 * m, logH, TRUE);
    y += logH + gap;
    MoveWindow(g_status, m, y, W - 2 * m, statusH, TRUE);
}

static HWND mk(const wchar_t *cls, const wchar_t *text, DWORD style, DWORD ex, int id, HWND parent) {
    HWND h = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10,
                             parent, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)g_font, TRUE);
    return h;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_main = hwnd;
        g_dpi = dpi_for_window(hwnd);
        g_font = ui_font_for_dpi(g_dpi);

        g_label = mk(L"STATIC", L"동영상 주소 (YouTube, Facebook 등) — 여러 개는 한 줄에 하나씩", 0, 0, IDC_LABEL, hwnd);
        g_url = mk(L"EDIT", L"", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
                   WS_EX_CLIENTEDGE, IDC_URL, hwnd);
        g_paste = mk(L"BUTTON", L"붙여넣기", WS_TABSTOP | BS_PUSHBUTTON, 0, IDC_PASTE, hwnd);
        g_down = mk(L"BUTTON", L"다운로드", WS_TABSTOP | BS_DEFPUSHBUTTON, 0, IDC_DOWN, hwnd);
        g_stop = mk(L"BUTTON", L"중지", WS_TABSTOP | BS_PUSHBUTTON | WS_DISABLED, 0, IDC_STOP, hwnd);
        g_datadir_btn = mk(L"BUTTON", L"저장 위치 변경", WS_TABSTOP | BS_PUSHBUTTON, 0, IDC_DATADIR, hwnd);
        g_open = mk(L"BUTTON", L"저장 폴더 열기", WS_TABSTOP | BS_PUSHBUTTON, 0, IDC_OPEN, hwnd);
        g_update = mk(L"BUTTON", L"yt-dlp 업데이트", WS_TABSTOP | BS_PUSHBUTTON, 0, IDC_UPDATE, hwnd);
        g_cap_label = mk(L"STATIC", L"화면 캡처 — 단축키는 이 프로그램이 켜져 있는 동안(최소화 포함) 어디서나 동작합니다", 0, 0, IDC_CAP_LABEL, hwnd);
        g_capture = mk(L"BUTTON", L"영역 캡처 (Ctrl+Alt+A)", WS_TABSTOP | BS_PUSHBUTTON, 0, IDC_CAPTURE, hwnd);
        g_caplist = mk(L"BUTTON", L"캡처 목록 (Ctrl+Alt+D)", WS_TABSTOP | BS_PUSHBUTTON, 0, IDC_CAPLIST, hwnd);
        g_texthist = mk(L"BUTTON", L"복사한 텍스트 (Ctrl+Alt+Q)", WS_TABSTOP | BS_PUSHBUTTON, 0, IDC_TEXTHIST, hwnd);
        g_capdir_btn = mk(L"BUTTON", L"캡처 폴더 열기", WS_TABSTOP | BS_PUSHBUTTON, 0, IDC_CAPDIR, hwnd);
        g_log = mk(L"EDIT", L"", WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
                   WS_EX_CLIENTEDGE, IDC_LOG, hwnd);
        g_status = mk(L"STATIC", L"", SS_LEFTNOWORDWRAP | SS_NOPREFIX, 0, IDC_STATUS, hwnd);
        SendMessageW(g_log, EM_SETLIMITTEXT, 8 * 1024 * 1024, 0);
        SendMessageW(g_url, EM_SETLIMITTEXT, 256 * 1024, 0);
        layout(hwnd);

        wchar_t line[1300];
        swprintf(line, 1300, L"동영상 다운로더 · 화면 캡처  v%ls", APP_VERSION);
        log_line(line);
        ensure_dir(g_outdir);
        ensure_dir(g_capdir);
        swprintf(line, 1300, L"동영상 저장 위치: %ls", g_outdir);
        log_line(line);
        swprintf(line, 1300, L"캡처 저장 위치: %ls", g_capdir);
        log_line(line);

        /* 전역 단축키 */
        {
            static const struct { int id; UINT vk; const wchar_t *name; } hk[] = {
                { HK_CAPTURE, 'A', L"Ctrl+Alt+A (영역 캡처)" },
                { HK_CAPLIST, 'D', L"Ctrl+Alt+D (캡처 목록)" },
                { HK_TEXTHIST, 'Q', L"Ctrl+Alt+Q (복사한 텍스트)" },
            };
            int k;
            for (k = 0; k < 3; k++) {
                if (!RegisterHotKey(hwnd, hk[k].id, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, hk[k].vk)) {
                    swprintf(line, 1300, L"[경고] 단축키 %ls 를 등록하지 못했습니다. 다른 프로그램이 이미 쓰고 있을 수 있습니다. (버튼으로는 사용 가능)", hk[k].name);
                    log_line(line);
                }
            }
        }
        if (!AddClipboardFormatListener(hwnd))
            log_line(L"[경고] 클립보드 감시를 시작하지 못해 '복사한 텍스트' 기록이 동작하지 않습니다.");
        if (file_exists(g_ytdlp)) {
            start_diag();
        } else {
            log_line(L"[오류] yt-dlp.exe 가 이 프로그램과 같은 폴더에 없습니다.");
            log_line(L"       https://github.com/yt-dlp/yt-dlp/releases/latest 에서 yt-dlp.exe 를 받아 같은 폴더에 넣어 주세요.");
            set_status(L"yt-dlp.exe 없음");
        }
        SetFocus(g_url);
        return 0;
    }
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) layout(hwnd);
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mi = (MINMAXINFO *)lp;
        mi->ptMinTrackSize.x = S(820);
        mi->ptMinTrackSize.y = S(460);
        return 0;
    }
    case WM_DPICHANGED: {
        RECT *r = (RECT *)lp;
        HFONT old = g_font;
        g_dpi = HIWORD(wp);
        g_font = ui_font_for_dpi(g_dpi);
        apply_font(hwnd, g_font);
        if (old && old != (HFONT)GetStockObject(DEFAULT_GUI_FONT)) DeleteObject(old);
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        layout(hwnd);
        return 0;
    }
    case WM_SETFOCUS:
        SetFocus(g_url);
        return 0;
    case WM_HOTKEY:
        if (wp == HK_CAPTURE) capture_region_start(FALSE);
        else if (wp == HK_CAPLIST) caplist_show();
        else if (wp == HK_TEXTHIST) texthist_show(GetForegroundWindow());
        return 0;
    case WM_CLIPBOARDUPDATE:
        texthist_on_clipboard_update();
        return 0;
    case WM_CTLCOLORSTATIC:
        if ((HWND)lp == g_log) {
            SetBkColor((HDC)wp, GetSysColor(COLOR_WINDOW));
            SetTextColor((HDC)wp, GetSysColor(COLOR_WINDOWTEXT));
            return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
        }
        break;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_PASTE: do_paste(); return 0;
        case IDC_DOWN:
        case IDOK:
            if (!g_running) start_download();
            return 0;
        case IDC_STOP:
            if (g_running) {
                kill_running();
                set_status(L"중지하는 중...");
            }
            return 0;
        case IDC_OPEN:
            CreateDirectoryW(g_outdir, NULL);
            ShellExecuteW(hwnd, L"open", g_outdir, NULL, NULL, SW_SHOWNORMAL);
            return 0;
        case IDC_CAPTURE: capture_region_start(TRUE); return 0;
        case IDC_CAPLIST: caplist_show(); return 0;
        case IDC_TEXTHIST: texthist_show(NULL); return 0;
        case IDC_DATADIR:
            if (!g_running) choose_datadir(hwnd);
            return 0;
        case IDC_CAPDIR:
            CreateDirectoryW(g_capdir, NULL);
            ShellExecuteW(hwnd, L"open", g_capdir, NULL, NULL, SW_SHOWNORMAL);
            return 0;
        case IDC_UPDATE:
            if (!g_running) {
                if (file_exists(g_ytdlp)) start_update();
                else log_line(L"[오류] yt-dlp.exe 가 이 프로그램과 같은 폴더에 없습니다.");
            }
            return 0;
        }
        break;
    case WM_APP_LOG: {
        wchar_t *s = (wchar_t *)lp;
        if (wp & LOGF_UI) ui_append(s);
        if (wp & LOGF_FILE) logfile_write(s);
        free(s);
        return 0;
    }
    case WM_APP_STATUS: {
        wchar_t *s = (wchar_t *)lp;
        set_status(s);
        free(s);
        return 0;
    }
    case WM_APP_DONE:
        on_done((int)wp, (Job *)lp);
        return 0;
    case WM_CLOSE:
        if (g_running) {
            if (MessageBoxW(hwnd, L"작업이 진행 중입니다. 중지하고 종료할까요?", L"동영상 다운로더",
                            MB_YESNO | MB_ICONQUESTION) != IDYES)
                return 0;
            kill_running();
        }
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        UnregisterHotKey(hwnd, HK_CAPTURE);
        UnregisterHotKey(hwnd, HK_CAPLIST);
        UnregisterHotKey(hwnd, HK_TEXTHIST);
        RemoveClipboardFormatListener(hwnd);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void init_paths(void) {
    wchar_t exe[1024];
    DWORD n = GetModuleFileNameW(NULL, exe, 1024);
    exe[(n < 1024) ? n : 1023] = 0;
    wchar_t *slash = wcsrchr(exe, L'\\');
    if (slash) *slash = 0;
    wcscpy(g_base, exe);
    swprintf(g_ytdlp, 1100, L"%ls\\yt-dlp.exe", g_base);
    swprintf(g_ffmpeg, 1100, L"%ls\\ffmpeg.exe", g_base);
    swprintf(g_ffdir, 1100, L"%ls\\ffmpeg", g_base);
    swprintf(g_ffdir_exe, 1200, L"%ls\\ffmpeg\\ffmpeg.exe", g_base);
    swprintf(g_deno, 1100, L"%ls\\deno.exe", g_base);

    wchar_t dir[1024];
    if (!load_saved_datadir(dir, 1024)) default_datadir(dir, 1024);
    apply_datadir(dir);
    ensure_dir(g_datadir);

    wchar_t logpath[1100];
    swprintf(logpath, 1100, L"%ls\\%ls", g_datadir, LOG_NAME);
    g_logfile = CreateFileW(logpath, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, NULL);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR cmd, int show) {
    (void)hPrev; (void)cmd;
    g_inst = hInst;

    /* 이미 실행 중이면 그 창을 앞으로 가져오고 끝냄 (단축키가 겹치지 않도록) */
    HANDLE single = CreateMutexW(NULL, FALSE, SINGLE_MUTEX);
    if (single && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(APP_CLASS, NULL);
        if (other) {
            if (IsIconic(other)) ShowWindow(other, SW_RESTORE);
            SetForegroundWindow(other);
        }
        return 0;
    }

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES };
    InitCommonControlsEx(&icc);

    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (u32) {
        pGetDpiForWindow = (GetDpiForWindow_t)(void *)GetProcAddress(u32, "GetDpiForWindow");
        pSpiForDpi = (SpiForDpi_t)(void *)GetProcAddress(u32, "SystemParametersInfoForDpi");
    }
    g_dpi = system_dpi();
    gdip_init();

    InitializeCriticalSection(&g_cs);
    OleInitialize(NULL);
    init_paths();

    g_job = CreateJobObjectW(NULL, NULL);
    if (g_job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
        ZeroMemory(&li, sizeof(li));
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(g_job, JobObjectExtendedLimitInformation, &li, sizeof(li));
    }

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = APP_CLASS;
    if (!RegisterClassExW(&wc)) return 1;

    HWND hwnd = CreateWindowExW(0, APP_CLASS, APP_TITLE, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                CW_USEDEFAULT, CW_USEDEFAULT, S(860), S(640),
                                NULL, NULL, hInst, NULL);
    if (!hwnd) return 1;
    /* 주 모니터와 배율이 다른 모니터에 떴다면 그 배율에 맞춰 크기 조정 (g_dpi 는 WM_CREATE 에서 갱신됨) */
    if (g_dpi != system_dpi())
        SetWindowPos(hwnd, NULL, 0, 0, S(860), S(640), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    if (g_logfile != INVALID_HANDLE_VALUE) CloseHandle(g_logfile);
    OleUninitialize();
    if (g_job) CloseHandle(g_job);
    return 0;
}
