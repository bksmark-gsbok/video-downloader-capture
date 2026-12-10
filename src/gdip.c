/* GDI+ 로 PNG 저장/불러오기, 썸네일 만들기 */
#include "app.h"
#include <gdiplus.h>

static ULONG_PTR s_token;
static BOOL s_ok;

/* PNG 인코더 CLSID {557CF406-1A04-11D3-9A73-0000F81EF32E} */
static const CLSID CLSID_PngEncoder =
    { 0x557cf406, 0x1a04, 0x11d3, { 0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e } };

BOOL gdip_init(void) {
    if (s_ok) return TRUE;
    GdiplusStartupInput in;
    ZeroMemory(&in, sizeof(in));
    in.GdiplusVersion = 1;
    s_ok = (GdiplusStartup(&s_token, &in, NULL) == Ok);
    return s_ok;
}

BOOL gdip_save_png(HBITMAP hbm, const wchar_t *path) {
    if (!gdip_init()) return FALSE;
    GpBitmap *bmp = NULL;
    if (GdipCreateBitmapFromHBITMAP(hbm, NULL, &bmp) != Ok || !bmp) return FALSE;
    GpStatus st = GdipSaveImageToFile((GpImage *)bmp, path, &CLSID_PngEncoder, NULL);
    GdipDisposeImage((GpImage *)bmp);
    return st == Ok;
}

HBITMAP gdip_load_hbitmap(const wchar_t *path, int *w, int *h) {
    if (!gdip_init()) return NULL;
    GpBitmap *bmp = NULL;
    if (GdipCreateBitmapFromFile(path, &bmp) != Ok || !bmp) return NULL;
    UINT iw = 0, ih = 0;
    GdipGetImageWidth((GpImage *)bmp, &iw);
    GdipGetImageHeight((GpImage *)bmp, &ih);
    HBITMAP hbm = NULL;
    GdipCreateHBITMAPFromBitmap(bmp, &hbm, 0xFFFFFFFF);
    GdipDisposeImage((GpImage *)bmp);
    if (w) *w = (int)iw;
    if (h) *h = (int)ih;
    return hbm;
}

HBITMAP gdip_make_thumb(const wchar_t *path, int tw, int th, int *ow, int *oh) {
    if (!gdip_init()) return NULL;
    GpBitmap *src = NULL;
    if (GdipCreateBitmapFromFile(path, &src) != Ok || !src) return NULL;
    UINT iw = 0, ih = 0;
    GdipGetImageWidth((GpImage *)src, &iw);
    GdipGetImageHeight((GpImage *)src, &ih);
    if (ow) *ow = (int)iw;
    if (oh) *oh = (int)ih;
    HBITMAP hbm = NULL;
    if (iw > 0 && ih > 0) {
        double sx = (double)tw / iw, sy = (double)th / ih;
        double s = sx < sy ? sx : sy;
        if (s > 1.0) s = 1.0;
        int dw = (int)(iw * s + 0.5), dh = (int)(ih * s + 0.5);
        if (dw < 1) dw = 1;
        if (dh < 1) dh = 1;
        GpBitmap *canvas = NULL;
        if (GdipCreateBitmapFromScan0(tw, th, 0, PixelFormat32bppRGB, NULL, &canvas) == Ok && canvas) {
            GpGraphics *g = NULL;
            if (GdipGetImageGraphicsContext((GpImage *)canvas, &g) == Ok && g) {
                GdipGraphicsClear(g, 0xFFEEEEEE);
                GdipSetInterpolationMode(g, InterpolationModeHighQualityBicubic);
                GdipDrawImageRectI(g, (GpImage *)src, (tw - dw) / 2, (th - dh) / 2, dw, dh);
                GdipDeleteGraphics(g);
                GdipCreateHBITMAPFromBitmap(canvas, &hbm, 0xFFEEEEEE);
            }
            GdipDisposeImage((GpImage *)canvas);
        }
    }
    GdipDisposeImage((GpImage *)src);
    return hbm;
}

BYTE *gdip_load_bgra(const wchar_t *path, int max_dim, int *w, int *h) {
    if (!gdip_init()) return NULL;
    GpBitmap *src = NULL;
    if (GdipCreateBitmapFromFile(path, &src) != Ok || !src) return NULL;
    UINT iw = 0, ih = 0;
    GdipGetImageWidth((GpImage *)src, &iw);
    GdipGetImageHeight((GpImage *)src, &ih);
    BYTE *out = NULL;
    if (iw > 0 && ih > 0 && (int)iw <= max_dim && (int)ih <= max_dim) {
        int scale = ((int)iw * 2 <= max_dim && (int)ih * 2 <= max_dim) ? 2 : 1;
        int cw = (int)iw * scale, ch = (int)ih * scale;
        GpBitmap *canvas = NULL;
        if (GdipCreateBitmapFromScan0(cw, ch, 0, PixelFormat32bppARGB, NULL, &canvas) == Ok && canvas) {
            GpGraphics *g = NULL;
            if (GdipGetImageGraphicsContext((GpImage *)canvas, &g) == Ok && g) {
                GdipGraphicsClear(g, 0xFFFFFFFF);
                GdipSetInterpolationMode(g, InterpolationModeHighQualityBicubic);
                GdipDrawImageRectI(g, (GpImage *)src, 0, 0, cw, ch);
                GdipDeleteGraphics(g);
                BitmapData bd;
                GpRect rc = { 0, 0, cw, ch };
                ZeroMemory(&bd, sizeof(bd));
                if (GdipBitmapLockBits(canvas, &rc, ImageLockModeRead, PixelFormat32bppARGB, &bd) == Ok) {
                    out = (BYTE *)malloc((size_t)cw * ch * 4);
                    if (out) {
                        int y;
                        for (y = 0; y < ch; y++)
                            memcpy(out + (size_t)y * cw * 4, (BYTE *)bd.Scan0 + (ptrdiff_t)y * bd.Stride, (size_t)cw * 4);
                        /* 알파는 모두 불투명으로 */
                        size_t i, n = (size_t)cw * ch;
                        for (i = 0; i < n; i++) out[i * 4 + 3] = 0xFF;
                        if (w) *w = cw;
                        if (h) *h = ch;
                    }
                    GdipBitmapUnlockBits(canvas, &bd);
                }
            }
            GdipDisposeImage((GpImage *)canvas);
        }
    }
    GdipDisposeImage((GpImage *)src);
    return out;
}
