/* 영역 캡처: 화면 전체를 먼저 찍어 두고, 그 위에서 드래그로 영역을 고름 */
#include "app.h"

#define OV_CLASS L"VDL_CaptureOverlay"

static HWND s_ov;
static HDC s_shotDC, s_dimDC;
static HBITMAP s_shotBmp, s_dimBmp, s_shotOld, s_dimOld;
static int s_vx, s_vy, s_vw, s_vh;
static BOOL s_drag, s_has_sel, s_closing;
static BOOL s_hid_main, s_hid_list;
static POINT s_p0, s_p1;
static POINT s_hint_pt;          /* 안내 문구를 그릴 위치(오버레이 좌표) */
static HFONT s_font;
static int s_dpi = 96;

BOOL capture_is_active(void) { return s_ov != NULL; }

static void norm_rect(RECT *r) {
    r->left = min(s_p0.x, s_p1.x);
    r->right = max(s_p0.x, s_p1.x);
    r->top = min(s_p0.y, s_p1.y);
    r->bottom = max(s_p0.y, s_p1.y);
    if (r->left < 0) r->left = 0;
    if (r->top < 0) r->top = 0;
    if (r->right > s_vw) r->right = s_vw;
    if (r->bottom > s_vh) r->bottom = s_vh;
}

/* 선택 영역 + 테두리 + 크기 표시가 그려지는 범위 */
static void dirty_rect(RECT *d) {
    RECT r;
    norm_rect(&r);
    int lab_h = scale_px(26, s_dpi), lab_w = scale_px(150, s_dpi);
    d->left = r.left - 4;
    d->top = r.top - lab_h - 6;
    d->right = max(r.right + 4, r.left + lab_w + 4);
    d->bottom = max(r.bottom + 4, r.top + lab_h + 6);
}

static void free_shots(void) {
    if (s_shotDC) { SelectObject(s_shotDC, s_shotOld); DeleteDC(s_shotDC); s_shotDC = NULL; }
    if (s_dimDC) { SelectObject(s_dimDC, s_dimOld); DeleteDC(s_dimDC); s_dimDC = NULL; }
    if (s_shotBmp) { DeleteObject(s_shotBmp); s_shotBmp = NULL; }
    if (s_dimBmp) { DeleteObject(s_dimBmp); s_dimBmp = NULL; }
    if (s_font) { DeleteObject(s_font); s_font = NULL; }
}

static void restore_windows(void) {
    if (s_hid_list && caplist_hwnd()) ShowWindow(caplist_hwnd(), SW_SHOWNA);
    if (s_hid_main) {
        ShowWindow(g_main, SW_SHOW);
        SetForegroundWindow(g_main);
    }
    s_hid_main = s_hid_list = FALSE;
}

static void close_overlay(void) {
    if (!s_ov || s_closing) return;
    s_closing = TRUE;
    if (GetCapture() == s_ov) ReleaseCapture();
    DestroyWindow(s_ov);
    s_ov = NULL;
    free_shots();
    s_closing = FALSE;
}

static void cancel_capture(void) {
    if (!s_ov || s_closing) return;
    close_overlay();
    restore_windows();
    set_status(L"캡처를 취소했습니다.");
}

static void finish_capture(const RECT *sel) {
    int w = sel->right - sel->left, h = sel->bottom - sel->top;
    HBITMAP crop = NULL;
    HDC cdc = CreateCompatibleDC(s_shotDC);
    if (cdc) {
        crop = CreateCompatibleBitmap(s_shotDC, w, h);
        if (crop) {
            HBITMAP old = (HBITMAP)SelectObject(cdc, crop);
            BitBlt(cdc, 0, 0, w, h, s_shotDC, sel->left, sel->top, SRCCOPY);
            SelectObject(cdc, old);
        }
        DeleteDC(cdc);
    }
    close_overlay();

    if (!crop) {
        log_line(L"[캡처] 이미지를 만들지 못했습니다.");
        restore_windows();
        return;
    }

    CreateDirectoryW(g_capdir, NULL);
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t path[1300];
    swprintf(path, 1300, L"%ls\\capture_%04d%02d%02d_%02d%02d%02d.png", g_capdir,
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES)
        swprintf(path, 1300, L"%ls\\capture_%04d%02d%02d_%02d%02d%02d_%03d.png", g_capdir,
                 st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);

    BOOL saved = gdip_save_png(crop, path);
    BOOL copied = clipboard_set_bitmap(g_main, crop);
    DeleteObject(crop);

    wchar_t msg[1500];
    if (saved) {
        swprintf(msg, 1500, L"[캡처] %d×%d 저장: %ls%ls", w, h, path,
                 copied ? L" (클립보드에도 복사)" : L"");
        log_line(msg);
        set_status(copied ? L"캡처를 저장하고 클립보드에 복사했습니다." : L"캡처를 저장했습니다.");
    } else {
        swprintf(msg, 1500, L"[캡처] 파일로 저장하지 못했습니다: %ls", path);
        log_line(msg);
        set_status(L"캡처 저장 실패");
    }
    restore_windows();
    caplist_notify_new();
}

static void draw_label(HDC dc, int x, int y, const wchar_t *text) {
    HFONT of = (HFONT)SelectObject(dc, s_font);
    SIZE sz;
    GetTextExtentPoint32W(dc, text, (int)wcslen(text), &sz);
    int pad = scale_px(6, s_dpi);
    RECT box = { x, y, x + sz.cx + pad * 2, y + sz.cy + pad };
    HBRUSH br = CreateSolidBrush(RGB(20, 20, 20));
    FillRect(dc, &box, br);
    DeleteObject(br);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TextOutW(dc, x + pad, y + pad / 2, text, (int)wcslen(text));
    SelectObject(dc, of);
}

static void paint_overlay(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc = ps.rcPaint;
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w > 0 && h > 0 && s_dimDC) {
        HDC m = CreateCompatibleDC(hdc);
        HBITMAP b = CreateCompatibleBitmap(hdc, w, h);
        HBITMAP ob = (HBITMAP)SelectObject(m, b);
        SetViewportOrgEx(m, -rc.left, -rc.top, NULL);   /* 이후는 오버레이 좌표 그대로 사용 */
        BitBlt(m, rc.left, rc.top, w, h, s_dimDC, rc.left, rc.top, SRCCOPY);
        if (s_has_sel) {
            RECT sel, is;
            norm_rect(&sel);
            if (IntersectRect(&is, &sel, &rc))
                BitBlt(m, is.left, is.top, is.right - is.left, is.bottom - is.top, s_shotDC, is.left, is.top, SRCCOPY);
            HPEN pen = CreatePen(PS_SOLID, 2, RGB(0, 160, 255));
            HPEN op = (HPEN)SelectObject(m, pen);
            HBRUSH obr = (HBRUSH)SelectObject(m, GetStockObject(NULL_BRUSH));
            Rectangle(m, sel.left, sel.top, sel.right + 1, sel.bottom + 1);
            SelectObject(m, obr);
            SelectObject(m, op);
            DeleteObject(pen);
            wchar_t t[64];
            swprintf(t, 64, L"%d × %d", (int)(sel.right - sel.left), (int)(sel.bottom - sel.top));
            int lab_h = scale_px(26, s_dpi);
            int ly = sel.top - lab_h - 2;
            if (ly < 0) ly = sel.top + 4;
            draw_label(m, sel.left, ly, t);
        } else {
            draw_label(m, s_hint_pt.x, s_hint_pt.y, L"드래그해서 캡처할 영역을 선택하세요  ·  취소: Esc 또는 오른쪽 클릭");
        }
        SetViewportOrgEx(m, 0, 0, NULL);
        BitBlt(hdc, rc.left, rc.top, w, h, m, 0, 0, SRCCOPY);
        SelectObject(m, ob);
        DeleteObject(b);
        DeleteDC(m);
    }
    EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK OvProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paint_overlay(hwnd);
        return 0;
    case WM_LBUTTONDOWN:
        s_p0.x = s_p1.x = (short)LOWORD(lp);
        s_p0.y = s_p1.y = (short)HIWORD(lp);
        s_drag = TRUE;
        s_has_sel = TRUE;
        SetCapture(hwnd);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_MOUSEMOVE:
        if (s_drag) {
            RECT a, b, u;
            dirty_rect(&a);
            s_p1.x = (short)LOWORD(lp);
            s_p1.y = (short)HIWORD(lp);
            dirty_rect(&b);
            UnionRect(&u, &a, &b);
            InvalidateRect(hwnd, &u, FALSE);
        }
        return 0;
    case WM_LBUTTONUP:
        if (s_drag) {
            s_p1.x = (short)LOWORD(lp);
            s_p1.y = (short)HIWORD(lp);
            s_drag = FALSE;
            ReleaseCapture();
            RECT sel;
            norm_rect(&sel);
            if (sel.right - sel.left < 4 || sel.bottom - sel.top < 4) {
                s_has_sel = FALSE;              /* 너무 작으면 다시 고르게 함 */
                InvalidateRect(hwnd, NULL, FALSE);
            } else {
                finish_capture(&sel);
            }
        }
        return 0;
    case WM_RBUTTONDOWN:
        cancel_capture();
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) cancel_capture();
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && !s_closing && !s_drag) cancel_capture();
        return 0;
    case WM_DPICHANGED:
        return 0;   /* 화면 전체를 덮는 창이므로 크기를 바꾸지 않음 */
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void capture_region_start(BOOL hide_own_windows) {
    static BOOL registered = FALSE;
    if (s_ov) return;

    s_hid_main = s_hid_list = FALSE;
    if (hide_own_windows) {
        HWND lst = caplist_hwnd();
        if (lst && IsWindowVisible(lst) && !IsIconic(lst)) { ShowWindow(lst, SW_HIDE); s_hid_list = TRUE; }
        if (IsWindowVisible(g_main) && !IsIconic(g_main)) { ShowWindow(g_main, SW_HIDE); s_hid_main = TRUE; }
        if (s_hid_main || s_hid_list) Sleep(350);   /* 창이 사라진 화면이 그려질 때까지 잠깐 대기 */
    }

    s_vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    s_vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    s_vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    s_vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);

    HDC scr = GetDC(NULL);
    BOOL ok = FALSE;
    s_shotDC = CreateCompatibleDC(scr);
    s_dimDC = CreateCompatibleDC(scr);
    s_shotBmp = CreateCompatibleBitmap(scr, s_vw, s_vh);
    s_dimBmp = CreateCompatibleBitmap(scr, s_vw, s_vh);
    if (s_shotDC && s_dimDC && s_shotBmp && s_dimBmp) {
        s_shotOld = (HBITMAP)SelectObject(s_shotDC, s_shotBmp);
        s_dimOld = (HBITMAP)SelectObject(s_dimDC, s_dimBmp);
        ok = BitBlt(s_shotDC, 0, 0, s_vw, s_vh, scr, s_vx, s_vy, SRCCOPY | CAPTUREBLT);
        if (ok) {
            BitBlt(s_dimDC, 0, 0, s_vw, s_vh, s_shotDC, 0, 0, SRCCOPY);
            /* 어둡게: 검은 1x1 비트맵을 반투명으로 덮음 */
            HDC one = CreateCompatibleDC(scr);
            HBITMAP b1 = CreateCompatibleBitmap(scr, 1, 1);
            if (one && b1) {
                HBITMAP o1 = (HBITMAP)SelectObject(one, b1);
                SetPixel(one, 0, 0, RGB(0, 0, 0));
                BLENDFUNCTION bf = { AC_SRC_OVER, 0, 115, 0 };
                GdiAlphaBlend(s_dimDC, 0, 0, s_vw, s_vh, one, 0, 0, 1, 1, bf);
                SelectObject(one, o1);
            }
            if (b1) DeleteObject(b1);
            if (one) DeleteDC(one);
        }
    }
    ReleaseDC(NULL, scr);
    if (!ok) {
        if (s_shotDC && s_shotOld) SelectObject(s_shotDC, s_shotOld);
        if (s_dimDC && s_dimOld) SelectObject(s_dimDC, s_dimOld);
        s_shotOld = s_dimOld = NULL;
        if (s_shotDC) { DeleteDC(s_shotDC); s_shotDC = NULL; }
        if (s_dimDC) { DeleteDC(s_dimDC); s_dimDC = NULL; }
        if (s_shotBmp) { DeleteObject(s_shotBmp); s_shotBmp = NULL; }
        if (s_dimBmp) { DeleteObject(s_dimBmp); s_dimBmp = NULL; }
        log_line(L"[캡처] 화면을 가져오지 못했습니다.");
        restore_windows();
        return;
    }

    if (!registered) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = OvProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(NULL, IDC_CROSS);
        wc.lpszClassName = OV_CLASS;
        RegisterClassExW(&wc);
        registered = TRUE;
    }

    s_drag = s_has_sel = s_closing = FALSE;

    /* 안내 문구는 마우스가 있는 모니터의 위쪽에 */
    POINT cur;
    GetCursorPos(&cur);
    HMONITOR mon = MonitorFromPoint(cur, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);

    s_ov = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, OV_CLASS, L"", WS_POPUP,
                           s_vx, s_vy, s_vw, s_vh, NULL, NULL, g_inst, NULL);
    if (!s_ov) {
        free_shots();
        log_line(L"[캡처] 캡처 화면을 띄우지 못했습니다.");
        restore_windows();
        return;
    }
    s_dpi = dpi_for_window(s_ov);
    s_font = ui_font_for_dpi(s_dpi);
    s_hint_pt.x = mi.rcMonitor.left - s_vx + scale_px(24, s_dpi);
    s_hint_pt.y = mi.rcMonitor.top - s_vy + scale_px(24, s_dpi);

    ShowWindow(s_ov, SW_SHOW);
    SetForegroundWindow(s_ov);
    SetFocus(s_ov);
    UpdateWindow(s_ov);
}
