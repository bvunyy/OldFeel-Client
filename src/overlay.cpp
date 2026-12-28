// FPS counter: a small click-through window kept over the bottom-left corner of the game.
// It never touches the game's rendering (no cost to the game's frame rate, works on D3D11 and
// D3D12 alike). Frame times come from the Present hook with the high-resolution timer:
//   FPS      frames shown in the last second / the time they took (updated twice a second)
//   ms       average frame time over that second
//   1% low   the frame rate of the slowest 1% of frames over the last 5 seconds
#include "overlay.h"
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <vector>
#include "config.h"
#include "display.h"
#include "log.h"
#include "netwatch.h"

namespace {

constexpr uint32_t N = 16384;                 // frame-time ring (5 s at > 3000 FPS)
int64_t g_t[N];
std::atomic<uint64_t> g_n{ 0 };
std::atomic<HWND> g_game{ nullptr };
LARGE_INTEGER g_freq;

struct Stats { bool live = false; double fps = 0, ms = 0, low = 0; };

Stats compute() {
    Stats s;
    uint64_t n = g_n.load(std::memory_order_acquire);
    if (n < 2) return s;
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    const double f = (double)g_freq.QuadPart;
    int64_t last = g_t[(n - 1) % N];
    if ((now.QuadPart - last) / f > 1.0) return s;         // nothing shown for a second: paused / loading
    // last second
    uint64_t i = n - 1, count = 1;
    int64_t first = last;
    while (i > 0 && n - i < N - 1) {
        int64_t t = g_t[(i - 1) % N];
        if ((last - t) / f > 1.0) break;
        first = t; count++; i--;
    }
    if (count < 2) return s;
    double span = (last - first) / f;
    s.fps = (count - 1) / span;
    s.ms = 1000.0 * span / (count - 1);
    // 1% low over the last 5 s: the 99th percentile frame time
    std::vector<double> dt;
    for (uint64_t k = n - 1; k > 0 && n - k < N - 1; k--) {
        int64_t a = g_t[(k - 1) % N], b = g_t[k % N];
        if ((last - a) / f > 5.0) break;
        dt.push_back((b - a) / f);
    }
    if (!dt.empty()) {
        size_t p = (std::min)(dt.size() - 1, (size_t)(dt.size() * 0.99));
        std::nth_element(dt.begin(), dt.begin() + p, dt.end());
        s.low = dt[p] > 0 ? 1.0 / dt[p] : 0;
    }
    s.live = true;
    return s;
}

HWND g_wnd = nullptr;
std::wstring g_testPng;                       // OLDFEEL_FPS_TEST=<png>: shown without focus, each drawing saved

void savePng(Gdiplus::Bitmap& bmp, const std::wstring& path) {
    UINT n = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&n, &size);
    std::vector<BYTE> buf(size);
    auto* enc = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buf.data());
    Gdiplus::GetImageEncoders(n, size, enc);
    for (UINT i = 0; i < n; i++)
        if (wcscmp(enc[i].MimeType, L"image/png") == 0) { bmp.Save(path.c_str(), &enc[i].Clsid, nullptr); return; }
}
SIZE g_size{ 0, 0 };
std::wstring g_line1, g_line2, g_line3;      // empty lines are left out
std::mutex g_noticeMu;
std::wstring g_notice;
ULONGLONG g_noticeUntil = 0;

std::wstring currentNotice() {
    std::lock_guard<std::mutex> l(g_noticeMu);
    return GetTickCount64() < g_noticeUntil ? g_notice : std::wstring();
}
UINT g_dpi = 96;

// draws the pill into a premultiplied 32-bit bitmap and hands it to the layered window; corner = its
// bottom left. A notice goes on top, so the counter underneath stays where it is.
void render(POINT corner) {
    using namespace Gdiplus;
    const float k = g_dpi / 96.0f;
    FontFamily fam(L"Segoe UI");
    Font bigFont(&fam, 17 * k, FontStyleBold, UnitPixel), smallFont(&fam, 11.5f * k, FontStyleRegular, UnitPixel);
    RectF r1, r2, r3;
    {
        Bitmap probe(1, 1, PixelFormat32bppPARGB);
        Graphics g(&probe);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        if (!g_line1.empty()) g.MeasureString(g_line1.c_str(), -1, &bigFont, PointF(0, 0), &r1);
        if (!g_line2.empty()) g.MeasureString(g_line2.c_str(), -1, &smallFont, PointF(0, 0), &r2);
        if (!g_line3.empty()) g.MeasureString(g_line3.c_str(), -1, &smallFont, PointF(0, 0), &r3);
    }
    const float padX = 8 * k, padY = 4 * k, gap = g_line1.empty() ? 0 : -2 * k;
    int w = (int)std::ceil((std::max)((std::max)(r1.Width, r2.Width), r3.Width) + 2 * padX);
    int h = (int)std::ceil(r1.Height + gap + r2.Height + r3.Height + 2 * padY);

    BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr), mem = CreateCompatibleDC(screen);
    HBITMAP dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib) { DeleteDC(mem); ReleaseDC(nullptr, screen); return; }
    HGDIOBJ old = SelectObject(mem, dib);
    {
        Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Graphics g(&bmp);
        g.Clear(Color(0, 0, 0, 0));
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        GraphicsPath pill;                                   // rounded background
        float rad = 6 * k, W = (float)w - 1, H = (float)h - 1;
        pill.AddArc(0.0f, 0.0f, 2 * rad, 2 * rad, 180, 90);
        pill.AddArc(W - 2 * rad, 0.0f, 2 * rad, 2 * rad, 270, 90);
        pill.AddArc(W - 2 * rad, H - 2 * rad, 2 * rad, 2 * rad, 0, 90);
        pill.AddArc(0.0f, H - 2 * rad, 2 * rad, 2 * rad, 90, 90);
        pill.CloseFigure();
        SolidBrush bg(Color(120, 0, 0, 0));
        g.FillPath(&bg, &pill);
        SolidBrush shadow(Color(150, 0, 0, 0)), white(Color(255, 255, 255, 255)), grey(Color(255, 200, 200, 200)), amber(Color(255, 255, 196, 92));
        float s = (std::max)(1.0f, k);
        float y1 = padY + r3.Height;
        g.DrawString(g_line1.c_str(), -1, &bigFont, PointF(padX + s, y1 + s), &shadow);
        g.DrawString(g_line1.c_str(), -1, &bigFont, PointF(padX, y1), &white);
        float y2 = y1 + r1.Height + gap;
        g.DrawString(g_line2.c_str(), -1, &smallFont, PointF(padX + s, y2 + s), &shadow);
        g.DrawString(g_line2.c_str(), -1, &smallFont, PointF(padX, y2), &grey);
        float y3 = padY;
        g.DrawString(g_line3.c_str(), -1, &smallFont, PointF(padX + s, y3 + s), &shadow);
        g.DrawString(g_line3.c_str(), -1, &smallFont, PointF(padX, y3), &amber);
        if (!g_testPng.empty()) savePng(bmp, g_testPng);
    }
    SIZE sz{ w, h }; POINT src{ 0, 0 }, at{ corner.x, corner.y - h };
    BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(g_wnd, screen, &at, &sz, mem, &src, 0, &bf, ULW_ALPHA);
    g_size = sz;
    SelectObject(mem, old); DeleteObject(dib); DeleteDC(mem); ReleaseDC(nullptr, screen);
}

void tick(int& n) {
    HWND game = g_game.load();
    HWND root = game ? GetAncestor(game, GA_ROOT) : nullptr;
    displayTick(root);
    std::wstring notice = currentNotice();
    std::wstring net = netCounterLine();
    bool show = (g_cfg.fpsCounter || !net.empty() || !notice.empty()) && root && IsWindow(root) && !IsIconic(root) &&
                (GetForegroundWindow() == root || !g_testPng.empty());
    if (!show) { if (IsWindowVisible(g_wnd)) ShowWindow(g_wnd, SW_HIDE); n = 0; return; }

    RECT rc; GetClientRect(game, &rc);
    POINT at{ rc.left, rc.bottom }; ClientToScreen(game, &at);
    UINT dpi = GetDpiForWindow(game); if (!dpi) dpi = 96;
    int m = MulDiv(8, dpi, 96);
    at.x += m; at.y -= m;

    bool refresh = (n++ % 5) == 0 || notice != g_line3 || dpi != g_dpi || !IsWindowVisible(g_wnd);   // text twice a second
    if (refresh) {
        g_dpi = dpi;
        Stats s = compute();
        wchar_t a[64], b[96];
        if (s.live) {
            swprintf(a, 64, L"%.0f FPS", s.fps);
            swprintf(b, 96, L"%.1f ms   1%% low %.0f", s.ms, s.low);
        } else { swprintf(a, 64, L"-- FPS"); swprintf(b, 96, L"no frames"); }
        g_line1 = g_cfg.fpsCounter ? a : L"";
        g_line2 = g_cfg.fpsCounter ? b : L"";
        if (!net.empty()) g_line2 += (g_line2.empty() ? L"" : L"\n") + net;
        g_line3 = notice;
        render(at);
    } else {
        at.y -= g_size.cy;
        UpdateLayeredWindow(g_wnd, nullptr, &at, nullptr, nullptr, nullptr, 0, nullptr, 0);   // follow the window
    }
    if (!IsWindowVisible(g_wnd)) ShowWindow(g_wnd, SW_SHOWNOACTIVATE);
    SetWindowPos(g_wnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProcW(h, msg, w, l);
}

DWORD WINAPI thread(LPVOID) {
    Gdiplus::GdiplusStartupInput in;
    ULONG_PTR token = 0;
    if (Gdiplus::GdiplusStartup(&token, &in, nullptr) != Gdiplus::Ok) { logf("fps counter: GDI+ failed"); return 0; }
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW wc{}; wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"OldFeelFps";
    RegisterClassW(&wc);
    g_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                            wc.lpszClassName, L"OldFeel FPS", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
    if (!g_wnd) { logf("fps counter: no window"); return 0; }
    SetTimer(g_wnd, 1, 100, nullptr);
    int n = 0;
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (m.message == WM_TIMER && m.hwnd == g_wnd) tick(n);
        else { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    return 0;
}

} // namespace

void fpsFrame(HWND game) {
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    uint64_t i = g_n.load(std::memory_order_relaxed);
    g_t[i % N] = t.QuadPart;
    g_n.store(i + 1, std::memory_order_release);
    if (game) g_game.store(game, std::memory_order_relaxed);
}

void overlayNotice(const std::wstring& text) {
    std::lock_guard<std::mutex> l(g_noticeMu);
    g_notice = text;
    g_noticeUntil = GetTickCount64() + 12000;
}

void startOverlay() {
    QueryPerformanceFrequency(&g_freq);
    wchar_t test[MAX_PATH];
    if (GetEnvironmentVariableW(L"OLDFEEL_FPS_TEST", test, MAX_PATH)) g_testPng = test;
    if (GetEnvironmentVariableW(L"OLDFEEL_NOTICE_TEST", test, MAX_PATH)) overlayNotice(test);
    if (HANDLE t = CreateThread(nullptr, 0, thread, nullptr, 0, nullptr)) CloseHandle(t);
}
