/*
 * 복사한 텍스트 기록: 클립보드에 복사된 텍스트를 메모리에만 기억해 두었다가
 * 목록에서 골라 다시 붙여넣는다. 프로그램을 끄면 모두 사라진다.
 * 비밀번호 관리자 등이 "기록하지 말라"고 표시한 내용은 저장하지 않는다.
 */
#include "app.h"

#define TH_CLASS   L"VDL_TextHistory"
#define TH_MAX     50
#define TH_MAXLEN  200000

static wchar_t *s_hist[TH_MAX];
static int s_n;

static HWND s_pop, s_lb, s_prev;
static HFONT s_font;
static WNDPROC s_lb_orig;
static BOOL s_choosing;
static int s_dpi = 96;

int texthist_count(void) { return s_n; }

static void hist_push(wchar_t *text) {   /* text 의 소유권을 가져감 */
    int i, j;
    for (i = 0; i < s_n; i++) {
        if (wcscmp(s_hist[i], text) == 0) {   /* 이미 있으면 맨 위로 */
            wchar_t *keep = s_hist[i];
            for (j = i; j > 0; j--) s_hist[j] = s_hist[j - 1];
            s_hist[0] = keep;
            free(text);
            return;
        }
    }
    if (s_n == TH_MAX) free(s_hist[--s_n]);
    for (j = s_n; j > 0; j--) s_hist[j] = s_hist[j - 1];
    s_hist[0] = text;
    s_n++;
}

void texthist_on_clipboard_update(void) {
    static UINT fmt_exclude, fmt_can_include;
    if (!fmt_exclude) {
        fmt_exclude = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
        fmt_can_include = RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
    }
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return;
    if (fmt_exclude && IsClipboardFormatAvailable(fmt_exclude)) return;

    int tries;
    BOOL opened = FALSE;
    for (tries = 0; tries < 5 && !opened; tries++) {
        opened = OpenClipboard(g_main);
        if (!opened) Sleep(20);
    }
    if (!opened) return;

    BOOL skip = FALSE;
    if (fmt_can_include && IsClipboardFormatAvailable(fmt_can_include)) {
        HANDLE hv = GetClipboardData(fmt_can_include);
        if (hv && GlobalSize(hv) >= sizeof(DWORD)) {
            DWORD *pv = (DWORD *)GlobalLock(hv);
            if (pv) { if (*pv == 0) skip = TRUE; GlobalUnlock(hv); }
        }
    }
    wchar_t *copy = NULL;
    if (!skip) {
        HANDLE h = GetClipboardData(CF_UNICODETEXT);
        if (h) {
            const wchar_t *p = (const wchar_t *)GlobalLock(h);
            if (p) {
                size_t maxch = GlobalSize(h) / sizeof(wchar_t), len = 0;
                while (len < maxch && p[len]) len++;
                if (len > 0 && len <= TH_MAXLEN) {
                    size_t i;
                    BOOL blank = TRUE;
                    for (i = 0; i < len; i++)
                        if (p[i] != L' ' && p[i] != L'\t' && p[i] != L'\r' && p[i] != L'\n') { blank = FALSE; break; }
                    if (!blank) {
                        copy = (wchar_t *)malloc((len + 1) * sizeof(wchar_t));
                        memcpy(copy, p, len * sizeof(wchar_t));
                        copy[len] = 0;
                    }
                }
                GlobalUnlock(h);
            }
        }
    }
    CloseClipboard();
    if (copy) hist_push(copy);
}

static void close_popup(void) {
    if (s_pop) {
        HWND h = s_pop;
        s_pop = NULL;
        DestroyWindow(h);
    }
}

static void send_ctrl_v(void) {
    INPUT in[4];
    ZeroMemory(in, sizeof(in));
    in[0].type = INPUT_KEYBOARD; in[0].ki.wVk = VK_CONTROL;
    in[1].type = INPUT_KEYBOARD; in[1].ki.wVk = 'V';
    in[2].type = INPUT_KEYBOARD; in[2].ki.wVk = 'V';        in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3].type = INPUT_KEYBOARD; in[3].ki.wVk = VK_CONTROL; in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, in, sizeof(INPUT));
}

static BOOL is_own_window(HWND h) {
    DWORD pid = 0;
    if (!h) return TRUE;
    GetWindowThreadProcessId(h, &pid);
    return pid == GetCurrentProcessId();
}

static void choose(int idx) {
    if (idx < 0 || idx >= s_n) return;
    s_choosing = TRUE;
    wchar_t *text = wdup(s_hist[idx]);
    HWND prev = s_prev;
    BOOL ok = clipboard_set_text(g_main, text);
    free(text);
    close_popup();
    if (ok && prev && IsWindow(prev) && !is_own_window(prev)) {
        SetForegroundWindow(prev);
        Sleep(150);                 /* 대상 창이 다시 활성화될 때까지 잠깐 대기 */
        if (GetForegroundWindow() == prev) {
            send_ctrl_v();
            set_status(L"복사 기록에서 고른 텍스트를 붙여넣었습니다.");
        } else {
            set_status(L"텍스트를 클립보드에 복사했습니다. Ctrl+V 로 붙여넣으세요.");
        }
    } else if (ok) {
        set_status(L"텍스트를 클립보드에 복사했습니다. Ctrl+V 로 붙여넣으세요.");
    }
    s_choosing = FALSE;
}

static void remove_item(int idx) {
    int j;
    if (idx < 0 || idx >= s_n) return;
    free(s_hist[idx]);
    for (j = idx; j < s_n - 1; j++) s_hist[j] = s_hist[j + 1];
    s_n--;
    SendMessageW(s_lb, LB_DELETESTRING, idx, 0);
    /* 번호를 다시 매기기 위해 목록을 새로 채움 */
    SendMessageW(s_lb, LB_RESETCONTENT, 0, 0);
}

static void fill_list(void) {
    int i;
    SendMessageW(s_lb, LB_RESETCONTENT, 0, 0);
    if (s_n == 0) {
        SendMessageW(s_lb, LB_ADDSTRING, 0, (LPARAM)L"(아직 복사한 텍스트가 없습니다)");
        return;
    }
    for (i = 0; i < s_n; i++) {
        wchar_t line[160];
        int k = swprintf(line, 16, L"%d.  ", i + 1);
        const wchar_t *p = s_hist[i];
        while (*p == L' ' || *p == L'\t' || *p == L'\r' || *p == L'\n') p++;
        while (*p && k < 120) {
            wchar_t c = *p++;
            if (c == L'\r') continue;
            if (c == L'\n' || c == L'\t') c = L' ';
            line[k++] = c;
        }
        if (*p) { line[k++] = L' '; line[k++] = 0x2026; }   /* … */
        line[k] = 0;
        SendMessageW(s_lb, LB_ADDSTRING, 0, (LPARAM)line);
    }
    SendMessageW(s_lb, LB_SETCURSEL, 0, 0);
}

static LRESULT CALLBACK LbProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_GETDLGCODE:
        return DLGC_WANTALLKEYS;
    case WM_KEYDOWN:
        if (wp == VK_RETURN) { choose((int)SendMessageW(hwnd, LB_GETCURSEL, 0, 0)); return 0; }
        if (wp == VK_ESCAPE) { close_popup(); return 0; }
        if (wp >= '1' && wp <= '9') { choose((int)(wp - '1')); return 0; }
        if (wp == VK_DELETE) {
            int sel = (int)SendMessageW(hwnd, LB_GETCURSEL, 0, 0);
            if (s_n > 0 && sel >= 0) {
                remove_item(sel);
                fill_list();
                if (s_n > 0) SendMessageW(s_lb, LB_SETCURSEL, sel < s_n ? sel : s_n - 1, 0);
            }
            return 0;
        }
        break;
    case WM_CHAR:
        return 0;   /* 글자 입력으로 인한 자동 검색/경고음 방지 */
    }
    return CallWindowProcW(s_lb_orig, hwnd, msg, wp, lp);
}

static LRESULT CALLBACK ThProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        s_dpi = dpi_for_window(hwnd);
        s_font = ui_font_for_dpi(s_dpi);
        s_lb = CreateWindowExW(0, L"LISTBOX", L"",
                               WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                               0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)301, g_inst, NULL);
        SendMessageW(s_lb, WM_SETFONT, (WPARAM)s_font, TRUE);
        s_lb_orig = (WNDPROC)SetWindowLongPtrW(s_lb, GWLP_WNDPROC, (LONG_PTR)LbProc);
        return 0;
    }
    case WM_SIZE:
        MoveWindow(s_lb, 0, 0, LOWORD(lp), HIWORD(lp), TRUE);
        return 0;
    case WM_SETFOCUS:
        SetFocus(s_lb);
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == 301 && HIWORD(wp) == LBN_DBLCLK)
            choose((int)SendMessageW(s_lb, LB_GETCURSEL, 0, 0));
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && !s_choosing && s_pop == hwnd) close_popup();
        return 0;
    case WM_CLOSE:
        close_popup();
        return 0;
    case WM_DESTROY:
        if (s_font) { DeleteObject(s_font); s_font = NULL; }
        s_lb = NULL;
        if (s_pop == hwnd) s_pop = NULL;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void texthist_show(HWND prev_foreground) {
    static BOOL registered = FALSE;
    if (!registered) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = ThProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wc.lpszClassName = TH_CLASS;
        RegisterClassExW(&wc);
        registered = TRUE;
    }
    if (s_pop) { close_popup(); return; }   /* 다시 누르면 닫기 */

    s_prev = prev_foreground;

    POINT pt;
    GetCursorPos(&pt);
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);

    int d = dpi_for_window(g_main);
    int w = scale_px(520, d), h = scale_px(360, d);
    int x = pt.x - w / 2, y = pt.y - scale_px(40, d);
    if (x + w > mi.rcWork.right) x = mi.rcWork.right - w;
    if (y + h > mi.rcWork.bottom) y = mi.rcWork.bottom - h;
    if (x < mi.rcWork.left) x = mi.rcWork.left;
    if (y < mi.rcWork.top) y = mi.rcWork.top;

    s_choosing = FALSE;
    s_pop = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, TH_CLASS,
                            L"복사한 텍스트  —  Enter/더블클릭/숫자키: 붙여넣기 · Del: 지우기 · Esc: 닫기",
                            WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME,
                            x, y, w, h, NULL, NULL, g_inst, NULL);
    if (!s_pop) return;
    fill_list();
    ShowWindow(s_pop, SW_SHOW);
    SetForegroundWindow(s_pop);
    SetFocus(s_lb);
}
