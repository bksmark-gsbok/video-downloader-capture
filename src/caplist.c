/* 캡처 목록: 저장된 캡처를 작은 그림으로 늘어놓고, 골라서 복사 / 글자 추출 / 삭제 */
#include "app.h"
#include <shlobj.h>

#define CL_CLASS   L"VDL_CaptureList"
#define MAX_ITEMS  60

#define IDC_CL_NEW     201
#define IDC_CL_COPY    202
#define IDC_CL_OCR     203
#define IDC_CL_DEL     204
#define IDC_CL_FOLDER  205
#define IDC_CL_REFRESH 206
#define IDC_CL_LIST    207
#define IDC_CL_TEXT    208
#define IDC_CL_STATUS  209

#define WM_CL_OCR_DONE (WM_APP + 20)   /* lParam: OcrJob* */

typedef struct {
    wchar_t path[1300];
    FILETIME ft;
    int w, h;
} CapItem;

typedef struct {
    wchar_t path[1300];
    wchar_t err[400];
    wchar_t *text;
    int number;
} OcrJob;

static HWND s_wnd, s_new, s_copy, s_ocr, s_del, s_folder, s_refresh, s_list, s_text, s_status;
static HFONT s_font;
static HIMAGELIST s_iml;
static int s_dpi = 96;
static CapItem *s_items;
static int s_count;
static BOOL s_ocr_busy;

HWND caplist_hwnd(void) { return s_wnd; }

static int X(int v) { return scale_px(v, s_dpi); }
static void cl_status(const wchar_t *s) { if (s_status) SetWindowTextW(s_status, s); }

static int cmp_items(const void *a, const void *b) {
    const CapItem *x = (const CapItem *)a, *y = (const CapItem *)b;
    return -CompareFileTime(&x->ft, &y->ft);   /* 최신이 먼저 */
}

static void load_items(void) {
    free(s_items);
    s_items = NULL;
    s_count = 0;
    wchar_t pat[1300];
    swprintf(pat, 1300, L"%ls\\*.png", g_capdir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    int cap = 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (s_count == cap) {
            cap = cap ? cap * 2 : 64;
            s_items = (CapItem *)realloc(s_items, cap * sizeof(CapItem));
        }
        CapItem *it = &s_items[s_count++];
        ZeroMemory(it, sizeof(*it));
        swprintf(it->path, 1300, L"%ls\\%ls", g_capdir, fd.cFileName);
        it->ft = fd.ftLastWriteTime;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (s_count > 1) qsort(s_items, s_count, sizeof(CapItem), cmp_items);
    if (s_count > MAX_ITEMS) s_count = MAX_ITEMS;
}

static void refresh_list(void) {
    if (!s_wnd) return;
    HCURSOR oc = SetCursor(LoadCursorW(NULL, IDC_WAIT));
    load_items();

    int tw = X(200), th = X(125);
    SendMessageW(s_list, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(s_list);
    HIMAGELIST niml = ImageList_Create(tw, th, ILC_COLOR32, s_count > 0 ? s_count : 1, 8);
    ListView_SetImageList(s_list, niml, LVSIL_NORMAL);
    if (s_iml) ImageList_Destroy(s_iml);
    s_iml = niml;
    ListView_SetIconSpacing(s_list, tw + X(26), th + X(48));

    int i;
    for (i = 0; i < s_count; i++) {
        CapItem *it = &s_items[i];
        int img = -1;
        HBITMAP hb = gdip_make_thumb(it->path, tw, th, &it->w, &it->h);
        if (hb) {
            img = ImageList_Add(s_iml, hb, NULL);
            DeleteObject(hb);
        }
        FILETIME lft;
        SYSTEMTIME st;
        FileTimeToLocalFileTime(&it->ft, &lft);
        FileTimeToSystemTime(&lft, &st);
        wchar_t label[128];
        swprintf(label, 128, L"%d.  %02d-%02d %02d:%02d:%02d  (%d×%d)", i + 1,
                 st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, it->w, it->h);
        LVITEMW lvi;
        ZeroMemory(&lvi, sizeof(lvi));
        lvi.mask = LVIF_TEXT | LVIF_IMAGE | LVIF_PARAM;
        lvi.iItem = i;
        lvi.pszText = label;
        lvi.iImage = img;
        lvi.lParam = i;
        SendMessageW(s_list, LVM_INSERTITEMW, 0, (LPARAM)&lvi);
    }
    SendMessageW(s_list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(s_list, NULL, TRUE);
    if (s_count > 0) {
        ListView_SetItemState(s_list, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(s_list, 0, FALSE);
    }
    wchar_t msg[200];
    if (s_count == 0) swprintf(msg, 200, L"저장된 캡처가 없습니다. [새 캡처]를 누르거나 Ctrl+Alt+A 로 캡처하세요.");
    else swprintf(msg, 200, L"캡처 %d개 (최근 %d개까지 표시) — 더블클릭·Enter·숫자키(1~9): 이미지 복사", s_count, MAX_ITEMS);
    cl_status(msg);
    SetCursor(oc);
}

static int selected_index(void) {
    int i = ListView_GetNextItem(s_list, -1, LVNI_SELECTED);
    return (i >= 0 && i < s_count) ? i : -1;
}

static void do_copy(int idx) {
    if (idx < 0 || idx >= s_count) { cl_status(L"먼저 캡처를 하나 선택하세요."); return; }
    HBITMAP hb = gdip_load_hbitmap(s_items[idx].path, NULL, NULL);
    wchar_t msg[200];
    if (hb && clipboard_set_bitmap(s_wnd, hb))
        swprintf(msg, 200, L"%d번 캡처를 클립보드에 복사했습니다. 원하는 곳에 Ctrl+V 로 붙여넣으세요.", idx + 1);
    else
        swprintf(msg, 200, L"%d번 캡처를 복사하지 못했습니다.", idx + 1);
    if (hb) DeleteObject(hb);
    cl_status(msg);
}

static void do_delete(int idx) {
    if (idx < 0 || idx >= s_count) { cl_status(L"먼저 캡처를 하나 선택하세요."); return; }
    wchar_t from[1302];
    ZeroMemory(from, sizeof(from));
    wcsncpy(from, s_items[idx].path, 1299);      /* 끝에 NUL 두 개가 필요 */
    SHFILEOPSTRUCTW op;
    ZeroMemory(&op, sizeof(op));
    op.hwnd = s_wnd;
    op.wFunc = FO_DELETE;
    op.pFrom = from;
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    int rc = SHFileOperationW(&op);
    refresh_list();
    cl_status(rc == 0 ? L"선택한 캡처를 휴지통으로 보냈습니다." : L"삭제하지 못했습니다.");
}

static DWORD WINAPI ocr_thread(LPVOID p) {
    OcrJob *job = (OcrJob *)p;
    job->text = ocr_file(job->path, job->err, 400);
    if (!PostMessageW(s_wnd, WM_CL_OCR_DONE, 0, (LPARAM)job)) {
        free(job->text);
        free(job);
    }
    return 0;
}

static void do_ocr(int idx) {
    if (idx < 0 || idx >= s_count) { cl_status(L"먼저 캡처를 하나 선택하세요."); return; }
    if (s_ocr_busy) return;
    OcrJob *job = (OcrJob *)calloc(1, sizeof(OcrJob));
    wcsncpy(job->path, s_items[idx].path, 1299);
    job->number = idx + 1;
    s_ocr_busy = TRUE;
    EnableWindow(s_ocr, FALSE);
    cl_status(L"글자를 추출하는 중입니다...");
    HANDLE th = CreateThread(NULL, 0, ocr_thread, job, 0, NULL);
    if (th) CloseHandle(th);
    else { s_ocr_busy = FALSE; EnableWindow(s_ocr, TRUE); free(job); cl_status(L"글자 추출을 시작하지 못했습니다."); }
}

static void on_ocr_done(OcrJob *job) {
    s_ocr_busy = FALSE;
    EnableWindow(s_ocr, TRUE);
    wchar_t msg[600];
    if (job->text) {
        /* 공백뿐인지 확인 */
        const wchar_t *p = job->text;
        while (*p == L' ' || *p == L'\r' || *p == L'\n' || *p == L'\t') p++;
        if (*p) {
            SetWindowTextW(s_text, job->text);
            BOOL copied = clipboard_set_text(s_wnd, job->text);
            swprintf(msg, 600, L"%d번 캡처에서 글자를 추출했습니다.%ls", job->number,
                     copied ? L" 클립보드에도 복사했습니다." : L"");
        } else {
            SetWindowTextW(s_text, L"");
            swprintf(msg, 600, L"%d번 캡처에서 글자를 찾지 못했습니다.", job->number);
        }
    } else {
        swprintf(msg, 600, L"글자 추출 실패: %ls", job->err[0] ? job->err : L"알 수 없는 오류");
        log_line(msg);
    }
    cl_status(msg);
    free(job->text);
    free(job);
}

static void cl_layout(void) {
    RECT rc;
    GetClientRect(s_wnd, &rc);
    int W = rc.right, H = rc.bottom;
    int m = X(10), gap = X(6), bh = X(30), sh = X(22), txh = X(110);
    int x = m, y = m;
    int bw[6] = { X(96), X(104), X(140), X(70), X(100), X(90) };
    HWND b[6] = { s_new, s_copy, s_ocr, s_del, s_folder, s_refresh };
    int i;
    for (i = 0; i < 6; i++) {
        MoveWindow(b[i], x, y, bw[i], bh, TRUE);
        x += bw[i] + gap;
    }
    y += bh + gap;
    int lh = H - y - gap - txh - gap - sh - X(4);
    if (lh < X(80)) lh = X(80);
    MoveWindow(s_list, m, y, W - 2 * m, lh, TRUE);
    y += lh + gap;
    MoveWindow(s_text, m, y, W - 2 * m, txh, TRUE);
    y += txh + gap;
    MoveWindow(s_status, m, y, W - 2 * m, sh, TRUE);
}

static HWND cl_mk(const wchar_t *cls, const wchar_t *text, DWORD style, DWORD ex, int id) {
    return CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10,
                           s_wnd, (HMENU)(INT_PTR)id, g_inst, NULL);
}

static LRESULT CALLBACK ClProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        s_wnd = hwnd;
        s_dpi = dpi_for_window(hwnd);
        s_font = ui_font_for_dpi(s_dpi);
        s_new = cl_mk(L"BUTTON", L"새 캡처", BS_PUSHBUTTON, 0, IDC_CL_NEW);
        s_copy = cl_mk(L"BUTTON", L"이미지 복사", BS_PUSHBUTTON, 0, IDC_CL_COPY);
        s_ocr = cl_mk(L"BUTTON", L"글자 추출 (OCR)", BS_PUSHBUTTON, 0, IDC_CL_OCR);
        s_del = cl_mk(L"BUTTON", L"삭제", BS_PUSHBUTTON, 0, IDC_CL_DEL);
        s_folder = cl_mk(L"BUTTON", L"폴더 열기", BS_PUSHBUTTON, 0, IDC_CL_FOLDER);
        s_refresh = cl_mk(L"BUTTON", L"새로 고침", BS_PUSHBUTTON, 0, IDC_CL_REFRESH);
        s_list = cl_mk(WC_LISTVIEWW, L"", WS_TABSTOP | LVS_ICON | LVS_SINGLESEL | LVS_AUTOARRANGE | LVS_SHOWSELALWAYS,
                       WS_EX_CLIENTEDGE, IDC_CL_LIST);
        s_text = cl_mk(L"EDIT", L"", WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
                       WS_EX_CLIENTEDGE, IDC_CL_TEXT);
        s_status = cl_mk(L"STATIC", L"", SS_LEFTNOWORDWRAP | SS_NOPREFIX, 0, IDC_CL_STATUS);
        SendMessageW(s_text, EM_SETLIMITTEXT, 4 * 1024 * 1024, 0);
        SendMessageW(s_text, EM_SETCUEBANNER, TRUE, (LPARAM)L"글자 추출 결과가 여기에 표시됩니다.");
        ListView_SetExtendedListViewStyle(s_list, LVS_EX_DOUBLEBUFFER);
        apply_font(hwnd, s_font);
        cl_layout();
        return 0;
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) cl_layout();
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mi = (MINMAXINFO *)lp;
        mi->ptMinTrackSize.x = X(700);
        mi->ptMinTrackSize.y = X(420);
        return 0;
    }
    case WM_DPICHANGED: {
        RECT *r = (RECT *)lp;
        HFONT old = s_font;
        s_dpi = HIWORD(wp);
        s_font = ui_font_for_dpi(s_dpi);
        apply_font(hwnd, s_font);
        if (old) DeleteObject(old);
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        cl_layout();
        refresh_list();
        return 0;
    }
    case WM_SETFOCUS:
        SetFocus(s_list);
        return 0;
    case WM_CTLCOLORSTATIC:
        if ((HWND)lp == s_text) {
            SetBkColor((HDC)wp, GetSysColor(COLOR_WINDOW));
            SetTextColor((HDC)wp, GetSysColor(COLOR_WINDOWTEXT));
            return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
        }
        break;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_CL_NEW: capture_region_start(TRUE); return 0;
        case IDC_CL_COPY: do_copy(selected_index()); return 0;
        case IDC_CL_OCR: do_ocr(selected_index()); return 0;
        case IDC_CL_DEL: do_delete(selected_index()); return 0;
        case IDC_CL_FOLDER:
            CreateDirectoryW(g_capdir, NULL);
            ShellExecuteW(hwnd, L"open", g_capdir, NULL, NULL, SW_SHOWNORMAL);
            return 0;
        case IDC_CL_REFRESH: refresh_list(); return 0;
        }
        break;
    case WM_NOTIFY: {
        NMHDR *nh = (NMHDR *)lp;
        if (nh->idFrom == IDC_CL_LIST) {
            if (nh->code == NM_DBLCLK || nh->code == NM_RETURN) {
                do_copy(selected_index());
                return 0;
            }
            if (nh->code == LVN_KEYDOWN) {
                NMLVKEYDOWN *kd = (NMLVKEYDOWN *)lp;
                if (kd->wVKey == VK_DELETE) do_delete(selected_index());
                else if (kd->wVKey >= '1' && kd->wVKey <= '9') {
                    int idx = kd->wVKey - '1';
                    if (idx < s_count) {
                        ListView_SetItemState(s_list, idx, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                        ListView_EnsureVisible(s_list, idx, FALSE);
                        do_copy(idx);
                    }
                } else if (kd->wVKey == VK_ESCAPE) PostMessageW(hwnd, WM_CLOSE, 0, 0);
                return 0;
            }
        }
        break;
    }
    case WM_CL_OCR_DONE:
        on_ocr_done((OcrJob *)lp);
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (s_iml) { ListView_SetImageList(s_list, NULL, LVSIL_NORMAL); ImageList_Destroy(s_iml); s_iml = NULL; }
        if (s_font) { DeleteObject(s_font); s_font = NULL; }
        free(s_items);
        s_items = NULL;
        s_count = 0;
        s_ocr_busy = FALSE;
        s_wnd = s_list = s_text = s_status = NULL;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void caplist_notify_new(void) {
    if (s_wnd) refresh_list();
}

void caplist_show(void) {
    static BOOL registered = FALSE;
    if (!registered) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = ClProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hIcon = LoadIconW(g_inst, MAKEINTRESOURCEW(1));
        wc.hIconSm = wc.hIcon;
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = CL_CLASS;
        RegisterClassExW(&wc);
        registered = TRUE;
    }
    if (!s_wnd) {
        int d = dpi_for_window(g_main);
        HWND h = CreateWindowExW(0, CL_CLASS, L"캡처 목록", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                 CW_USEDEFAULT, CW_USEDEFAULT, scale_px(920, d), scale_px(640, d),
                                 NULL, NULL, g_inst, NULL);
        if (!h) return;
        refresh_list();
    } else {
        refresh_list();
    }
    if (IsIconic(s_wnd)) ShowWindow(s_wnd, SW_RESTORE);
    else ShowWindow(s_wnd, SW_SHOW);
    SetForegroundWindow(s_wnd);
    SetFocus(s_list);
}
