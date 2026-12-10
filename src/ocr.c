/*
 * 글자 추출(OCR): Windows 10/11 에 내장된 Windows.Media.Ocr 를 C 에서 직접 호출.
 * WinRT 인터페이스를 헤더 없이 vtable 순번으로 부르므로, 아래 IID 와 순번은
 * Windows 메타데이터(Windows.Media.Ocr / Windows.Graphics.Imaging /
 * Windows.Security.Cryptography / Windows.Foundation)에 정의된 값과 일치해야 한다.
 *
 *   IInspectable 공통 6개(0~5) 뒤에 각 인터페이스의 메서드가 이어진다.
 *   ICryptographicBufferStatics : 9  = CreateFromByteArray
 *   ISoftwareBitmapStatics      : 9  = CreateCopyFromBuffer
 *   IOcrEngineStatics           : 6  = get_MaxImageDimension, 10 = TryCreateFromUserProfileLanguages
 *   IOcrEngine                  : 6  = RecognizeAsync
 *   IAsyncInfo                  : 7  = get_Status, 8 = get_ErrorCode
 *   IAsyncOperation<T>          : 8  = GetResults
 *   IOcrResult                  : 6  = get_Lines
 *   IVectorView<T>              : 6  = GetAt, 7 = get_Size
 *   IOcrLine                    : 7  = get_Text
 */
#include "app.h"

typedef void *WHSTR;

static const GUID IID_ICryptographicBufferStatics_ =
    { 0x320b7e22, 0x3cb0, 0x4cdf, { 0x86, 0x63, 0x1d, 0x28, 0x91, 0x00, 0x65, 0xeb } };
static const GUID IID_ISoftwareBitmapStatics_ =
    { 0xdf0385db, 0x672f, 0x4a9d, { 0x80, 0x6e, 0xc2, 0x44, 0x2f, 0x34, 0x3e, 0x86 } };
static const GUID IID_IOcrEngineStatics_ =
    { 0x5bffa85a, 0x3384, 0x3540, { 0x99, 0x40, 0x69, 0x91, 0x20, 0xd4, 0x28, 0xa8 } };
static const GUID IID_IAsyncInfo_ =
    { 0x00000036, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

#define BITMAP_PIXEL_FORMAT_BGRA8 87

typedef HRESULT (WINAPI *fnQI)(void *, const GUID *, void **);
typedef ULONG   (WINAPI *fnRelease)(void *);
typedef HRESULT (WINAPI *fnCreateFromByteArray)(void *, UINT32, const BYTE *, void **);
typedef HRESULT (WINAPI *fnCreateCopyFromBuffer)(void *, void *, INT32, INT32, INT32, void **);
typedef HRESULT (WINAPI *fnGetPtr)(void *, void **);
typedef HRESULT (WINAPI *fnPtrToPtr)(void *, void *, void **);
typedef HRESULT (WINAPI *fnGetU32)(void *, UINT32 *);
typedef HRESULT (WINAPI *fnGetI32)(void *, INT32 *);
typedef HRESULT (WINAPI *fnGetAt)(void *, UINT32, void **);
typedef HRESULT (WINAPI *fnGetHstr)(void *, WHSTR *);

#define VT(obj, slot, type) ((type)((*(void ***)(obj))[slot]))
#define RELEASE(p) do { if (p) { VT(p, 2, fnRelease)(p); (p) = NULL; } } while (0)

/* combase.dll 함수는 실행 시점에 찾는다 (없는 Windows 에서도 프로그램 자체는 뜨도록) */
typedef HRESULT (WINAPI *RoInitialize_t)(int);
typedef void    (WINAPI *RoUninitialize_t)(void);
typedef HRESULT (WINAPI *RoGetActivationFactory_t)(WHSTR, const GUID *, void **);
typedef HRESULT (WINAPI *WindowsCreateString_t)(const wchar_t *, UINT32, WHSTR *);
typedef HRESULT (WINAPI *WindowsDeleteString_t)(WHSTR);
typedef const wchar_t *(WINAPI *WindowsGetStringRawBuffer_t)(WHSTR, UINT32 *);

static RoInitialize_t pRoInitialize;
static RoUninitialize_t pRoUninitialize;
static RoGetActivationFactory_t pRoGetActivationFactory;
static WindowsCreateString_t pWindowsCreateString;
static WindowsDeleteString_t pWindowsDeleteString;
static WindowsGetStringRawBuffer_t pWindowsGetStringRawBuffer;

static BOOL load_winrt(void) {
    static int state = 0;   /* 0: 미확인, 1: 사용 가능, -1: 없음 */
    if (state) return state > 0;
    HMODULE m = LoadLibraryW(L"combase.dll");
    if (m) {
        pRoInitialize = (RoInitialize_t)(void *)GetProcAddress(m, "RoInitialize");
        pRoUninitialize = (RoUninitialize_t)(void *)GetProcAddress(m, "RoUninitialize");
        pRoGetActivationFactory = (RoGetActivationFactory_t)(void *)GetProcAddress(m, "RoGetActivationFactory");
        pWindowsCreateString = (WindowsCreateString_t)(void *)GetProcAddress(m, "WindowsCreateString");
        pWindowsDeleteString = (WindowsDeleteString_t)(void *)GetProcAddress(m, "WindowsDeleteString");
        pWindowsGetStringRawBuffer = (WindowsGetStringRawBuffer_t)(void *)GetProcAddress(m, "WindowsGetStringRawBuffer");
    }
    state = (pRoInitialize && pRoUninitialize && pRoGetActivationFactory && pWindowsCreateString &&
             pWindowsDeleteString && pWindowsGetStringRawBuffer) ? 1 : -1;
    return state > 0;
}

static HRESULT get_factory(const wchar_t *cls, const GUID *iid, void **out) {
    WHSTR hs = NULL;
    HRESULT hr = pWindowsCreateString(cls, (UINT32)wcslen(cls), &hs);
    if (FAILED(hr)) return hr;
    hr = pRoGetActivationFactory(hs, iid, out);
    pWindowsDeleteString(hs);
    return hr;
}

static void set_err(wchar_t *err, int cch, const wchar_t *what, HRESULT hr) {
    if (!err || cch <= 0) return;
    if (hr) swprintf(err, cch, L"%ls (오류 코드 0x%08lX)", what, (unsigned long)hr);
    else swprintf(err, cch, L"%ls", what);
}

/* 결과 문자열 이어 붙이기 */
typedef struct { wchar_t *p; size_t len, cap; } TB;
static void tb_add(TB *tb, const wchar_t *s, size_t n) {
    if (tb->len + n + 1 > tb->cap) {
        size_t nc = tb->cap ? tb->cap * 2 : 1024;
        while (nc < tb->len + n + 1) nc *= 2;
        tb->p = (wchar_t *)realloc(tb->p, nc * sizeof(wchar_t));
        tb->cap = nc;
    }
    memcpy(tb->p + tb->len, s, n * sizeof(wchar_t));
    tb->len += n;
    tb->p[tb->len] = 0;
}

wchar_t *ocr_file(const wchar_t *path, wchar_t *err, int errcch) {
    if (err && errcch > 0) err[0] = 0;
    if (!load_winrt()) {
        set_err(err, errcch, L"이 Windows 에서는 글자 추출 기능을 쓸 수 없습니다.", 0);
        return NULL;
    }

    HRESULT hrInit = pRoInitialize(1 /* RO_INIT_MULTITHREADED */);
    BOOL need_uninit = SUCCEEDED(hrInit);

    void *cryptoStatics = NULL, *bmpStatics = NULL, *ocrStatics = NULL;
    void *buffer = NULL, *bitmap = NULL, *engine = NULL, *op = NULL, *info = NULL;
    void *result = NULL, *lines = NULL;
    BYTE *pixels = NULL;
    TB tb = { 0 };
    wchar_t *ret = NULL;
    HRESULT hr;

    hr = get_factory(L"Windows.Media.Ocr.OcrEngine", &IID_IOcrEngineStatics_, &ocrStatics);
    if (FAILED(hr) || !ocrStatics) { set_err(err, errcch, L"Windows 글자 인식 엔진을 찾지 못했습니다.", hr); goto done; }

    UINT32 maxdim = 0;
    hr = VT(ocrStatics, 6, fnGetU32)(ocrStatics, &maxdim);
    if (FAILED(hr) || maxdim == 0) maxdim = 2600;
    if (maxdim > 4000) maxdim = 4000;   /* 2배 확대는 이 크기까지만 */

    hr = VT(ocrStatics, 10, fnGetPtr)(ocrStatics, &engine);
    if (FAILED(hr) || !engine) {
        set_err(err, errcch, L"Windows 에 글자 인식용 언어가 설치되어 있지 않습니다. (설정 > 시간 및 언어 > 언어에서 한국어/영어의 '광학 문자 인식' 기능 확인)", FAILED(hr) ? hr : 0);
        goto done;
    }

    int w = 0, h = 0;
    pixels = gdip_load_bgra(path, (int)maxdim, &w, &h);
    if (!pixels) { set_err(err, errcch, L"이미지를 읽지 못했거나 이미지가 너무 큽니다.", 0); goto done; }

    hr = get_factory(L"Windows.Security.Cryptography.CryptographicBuffer", &IID_ICryptographicBufferStatics_, &cryptoStatics);
    if (FAILED(hr) || !cryptoStatics) { set_err(err, errcch, L"글자 추출 준비에 실패했습니다(버퍼).", hr); goto done; }
    hr = VT(cryptoStatics, 9, fnCreateFromByteArray)(cryptoStatics, (UINT32)((size_t)w * h * 4), pixels, &buffer);
    if (FAILED(hr) || !buffer) { set_err(err, errcch, L"글자 추출 준비에 실패했습니다(버퍼 생성).", hr); goto done; }

    hr = get_factory(L"Windows.Graphics.Imaging.SoftwareBitmap", &IID_ISoftwareBitmapStatics_, &bmpStatics);
    if (FAILED(hr) || !bmpStatics) { set_err(err, errcch, L"글자 추출 준비에 실패했습니다(비트맵).", hr); goto done; }
    hr = VT(bmpStatics, 9, fnCreateCopyFromBuffer)(bmpStatics, buffer, BITMAP_PIXEL_FORMAT_BGRA8, w, h, &bitmap);
    if (FAILED(hr) || !bitmap) { set_err(err, errcch, L"글자 추출 준비에 실패했습니다(비트맵 생성).", hr); goto done; }

    hr = VT(engine, 6, fnPtrToPtr)(engine, bitmap, &op);
    if (FAILED(hr) || !op) { set_err(err, errcch, L"글자 인식을 시작하지 못했습니다.", hr); goto done; }

    hr = VT(op, 0, fnQI)(op, &IID_IAsyncInfo_, &info);
    if (FAILED(hr) || !info) { set_err(err, errcch, L"글자 인식 상태를 확인하지 못했습니다.", hr); goto done; }

    INT32 status = 0;
    int waited = 0;
    for (;;) {
        hr = VT(info, 7, fnGetI32)(info, &status);
        if (FAILED(hr) || status != 0 /* Started */) break;
        if (waited >= 30000) break;
        Sleep(20);
        waited += 20;
    }
    if (FAILED(hr) || status != 1 /* Completed */) {
        HRESULT ec = hr;
        if (SUCCEEDED(hr) && status == 3) VT(info, 8, fnGetI32)(info, (INT32 *)&ec);
        set_err(err, errcch, status == 0 ? L"글자 인식이 시간 안에 끝나지 않았습니다." : L"글자 인식에 실패했습니다.", ec);
        goto done;
    }

    hr = VT(op, 8, fnGetPtr)(op, &result);
    if (FAILED(hr) || !result) { set_err(err, errcch, L"글자 인식 결과를 받지 못했습니다.", hr); goto done; }
    hr = VT(result, 6, fnGetPtr)(result, &lines);
    if (FAILED(hr) || !lines) { set_err(err, errcch, L"글자 인식 결과(줄 목록)를 받지 못했습니다.", hr); goto done; }

    UINT32 n = 0, i;
    VT(lines, 7, fnGetU32)(lines, &n);
    for (i = 0; i < n; i++) {
        void *line = NULL;
        if (SUCCEEDED(VT(lines, 6, fnGetAt)(lines, i, &line)) && line) {
            WHSTR hs = NULL;
            if (SUCCEEDED(VT(line, 7, fnGetHstr)(line, &hs))) {
                UINT32 len = 0;
                const wchar_t *raw = pWindowsGetStringRawBuffer(hs, &len);
                if (raw && len) tb_add(&tb, raw, len);
                tb_add(&tb, L"\r\n", 2);
                if (hs) pWindowsDeleteString(hs);
            }
            RELEASE(line);
        }
    }
    if (!tb.p) tb_add(&tb, L"", 0);
    ret = tb.p;
    tb.p = NULL;

done:
    free(tb.p);
    RELEASE(lines);
    RELEASE(result);
    RELEASE(info);
    RELEASE(op);
    RELEASE(engine);
    RELEASE(bitmap);
    RELEASE(buffer);
    RELEASE(bmpStatics);
    RELEASE(cryptoStatics);
    RELEASE(ocrStatics);
    free(pixels);
    if (need_uninit) pRoUninitialize();
    return ret;
}
