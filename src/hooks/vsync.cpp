// VSync off: the game's own "VSync off" still leaves the GDK build capped at the monitor's refresh
// rate, because its flip-model swap chain is made without tearing allowed and windowed flip-model
// presents wait for the compositor. OldFeel adds DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING when the swap
// chain is created and presents with sync interval 0 + DXGI_PRESENT_ALLOW_TEARING.
//
// The flag can only be set at creation, so this needs OldFeel loaded before the game makes its
// swap chain (the client's Play button). Present is forced to interval 0 live from config.ini.
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_6.h>
#include <MinHook.h>
#include <atomic>
#include <mutex>
#include <map>
#include "../config.h"
#include "../log.h"
#include "hooks.h"
#include "../overlay.h"
#include "../perf.h"
#include "../framelimit.h"
#include "../frametimer.h"
#include "../zonestats.h"

namespace {

using CreateSwapChain_t = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**);
using CreateForHwnd_t = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*, HWND, const DXGI_SWAP_CHAIN_DESC1*,
                                                     const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*, IDXGIOutput*, IDXGISwapChain1**);
using CreateForCoreWindow_t = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*, IUnknown*, const DXGI_SWAP_CHAIN_DESC1*,
                                                           IDXGIOutput*, IDXGISwapChain1**);
using CreateForComposition_t = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*, const DXGI_SWAP_CHAIN_DESC1*,
                                                            IDXGIOutput*, IDXGISwapChain1**);
using Present_t = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Present1_t = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
using ResizeBuffers_t = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
using ResizeBuffers1_t = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, UINT, UINT, UINT, DXGI_FORMAT, UINT, const UINT*, IUnknown* const*);

CreateSwapChain_t oCreateSwapChain;
CreateForHwnd_t oCreateForHwnd;
CreateForCoreWindow_t oCreateForCoreWindow;
CreateForComposition_t oCreateForComposition;
Present_t oPresent;
Present1_t oPresent1;
ResizeBuffers_t oResizeBuffers;
ResizeBuffers1_t oResizeBuffers1;

bool g_tearingSupported = false;
std::mutex g_mu;
// What OldFeel changed on each swap chain it saw being made (or later, for Inject).
struct ScInfo {
    bool tearing = false;      // ALLOW_TEARING added at creation
    bool ownWait = false;      // FRAME_LATENCY_WAITABLE_OBJECT added by OldFeel: it waits after each Present
    HANDLE waitable = nullptr;
    int devLatency = -1;       // D3D11 fallback: frame latency set on the device (1 or 3), -1 = untouched
};
std::map<void*, ScInfo> g_sc;
std::atomic<bool> g_presentHooked{ false };

bool flipModel(DXGI_SWAP_EFFECT e) { return e == DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL || e == DXGI_SWAP_EFFECT_FLIP_DISCARD; }

ScInfo info(void* sc) {
    std::lock_guard<std::mutex> l(g_mu);
    auto it = g_sc.find(sc);
    return it == g_sc.end() ? ScInfo{} : it->second;
}

bool hasTearing(void* sc) { return info(sc).tearing; }

UINT addedFlags(void* sc) {                    // must be passed again on every resize
    ScInfo i = info(sc);
    return (i.tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0) | (i.ownWait ? DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT : 0);
}

// Low latency without a waitable swap chain (injected later, or not flip model): D3D11 devices take a
// frame latency directly, live. D3D12 swap chains have no such device, so nothing happens there.
void deviceLatency(IDXGISwapChain* sc) {
    int want = g_cfg.lowLatency ? 1 : 3;
    {
        std::lock_guard<std::mutex> l(g_mu);
        ScInfo& i = g_sc[sc];
        if (i.ownWait || i.devLatency == want || (i.devLatency == -1 && want == 3)) return;
        i.devLatency = want;
    }
    IDXGIDevice1* d = nullptr;
    if (SUCCEEDED(sc->GetDevice(IID_PPV_ARGS(&d)))) {
        d->SetMaximumFrameLatency(want);
        d->Release();
        logf("latency: D3D11 device frame latency %d", want);
    }
}

// after the game's Present: hold its next frame until the one just shown leaves the queue
void afterPresent(IDXGISwapChain* sc) {
    zones::Scope zone(ZONE_OLDFEEL_WAIT);
    if (g_cfg.lowLatency) {
        ScInfo i = info(sc);
        if (i.ownWait && i.waitable) WaitForSingleObject(i.waitable, 50);
    }
    frameLimit();
}

// frames per second, logged for the first half minute after the game starts presenting
std::atomic<int> g_frames{ 0 };
DWORD g_windowStart = 0;
int g_reports = 0;

void countFrame(bool tearing) {
    g_frames++;
    DWORD now = GetTickCount();
    if (!g_windowStart) { g_windowStart = now; return; }
    if (now - g_windowStart < 5000) return;
    if (g_reports < 6 || g_cfg.diag) {
        logf("vsync: %.0f frames/s (vsync_off=%d, tearing %s)", g_frames * 1000.0 / (now - g_windowStart),
             g_cfg.vsyncOff, tearing ? "on" : "off");
        g_reports++;
    }
    g_frames = 0;
    g_windowStart = now;
}

void adjustPresent(IDXGISwapChain* sc, UINT& sync, UINT& flags) {
    maybeReloadConfig();
    perfTick();
    if (!(flags & DXGI_PRESENT_TEST)) {               // FPS counter: the game's window and the frame's time
        static IDXGISwapChain* lastSc = nullptr;
        static HWND wnd = nullptr;
        if (sc != lastSc) { DXGI_SWAP_CHAIN_DESC d{}; if (SUCCEEDED(sc->GetDesc(&d))) wnd = d.OutputWindow; lastSc = sc; }
        fpsFrame(wnd);
    }
    bool tearing = hasTearing(sc);
    if (g_cfg.vsyncOff && !(flags & DXGI_PRESENT_TEST)) {
        sync = 0;
        BOOL fullscreen = FALSE;
        if (tearing && SUCCEEDED(sc->GetFullscreenState(&fullscreen, nullptr)) && !fullscreen)   // not allowed in exclusive fullscreen
            flags |= DXGI_PRESENT_ALLOW_TEARING;
    }
    if (!(flags & DXGI_PRESENT_TEST)) countFrame(tearing && g_cfg.vsyncOff);
    if (!(flags & DXGI_PRESENT_TEST)) deviceLatency(sc);
}

thread_local int t_depth = 0;          // dxgi may route Present through Present1: handle the outer call only

template <class F> HRESULT timedPresent(bool time, F present) {   // for the frame timer
    if (!time) return present();
    zones::Scope zone(ZONE_PRESENT);
    return present();
}

HRESULT STDMETHODCALLTYPE hkPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    bool outer = t_depth++ == 0;
    if (outer) adjustPresent(sc, sync, flags);
    HRESULT hr = timedPresent(outer && !(flags & DXGI_PRESENT_TEST), [&] { return oPresent(sc, sync, flags); });
    t_depth--;
    if (outer && !(flags & DXGI_PRESENT_TEST)) afterPresent(sc);
    return hr;
}

HRESULT STDMETHODCALLTYPE hkPresent1(IDXGISwapChain1* sc, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* p) {
    bool outer = t_depth++ == 0;
    if (outer) adjustPresent(sc, sync, flags);
    HRESULT hr = timedPresent(outer && !(flags & DXGI_PRESENT_TEST), [&] { return oPresent1(sc, sync, flags, p); });
    t_depth--;
    if (outer && !(flags & DXGI_PRESENT_TEST)) afterPresent(sc);
    return hr;
}

// the flags OldFeel added must be passed again on every resize
HRESULT STDMETHODCALLTYPE hkResizeBuffers(IDXGISwapChain* sc, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT flags) {
    flags |= addedFlags(sc);
    return oResizeBuffers(sc, n, w, h, f, flags);
}

HRESULT STDMETHODCALLTYPE hkResizeBuffers1(IDXGISwapChain3* sc, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT flags,
                                           const UINT* mask, IUnknown* const* queues) {
    flags |= addedFlags(sc);
    return oResizeBuffers1(sc, n, w, h, f, flags, mask, queues);
}

// Hooks Present / ResizeBuffers through a swap chain's vtable. dxgi uses the same code for D3D11 and
// D3D12 swap chains (checked: identical addresses), so one dummy swap chain at start covers the game.
void hookPresentFrom(IUnknown* sc) {
    if (!sc || g_presentHooked.exchange(true)) return;
    void** vt = *reinterpret_cast<void***>(sc);
    int ok = 0;
    ok += MH_CreateHook(vt[8], &hkPresent, reinterpret_cast<void**>(&oPresent)) == MH_OK && MH_EnableHook(vt[8]) == MH_OK;
    ok += MH_CreateHook(vt[13], &hkResizeBuffers, reinterpret_cast<void**>(&oResizeBuffers)) == MH_OK && MH_EnableHook(vt[13]) == MH_OK;
    IDXGISwapChain1* sc1 = nullptr;
    if (SUCCEEDED(sc->QueryInterface(IID_PPV_ARGS(&sc1)))) {
        void** v1 = *reinterpret_cast<void***>(sc1);
        ok += MH_CreateHook(v1[22], &hkPresent1, reinterpret_cast<void**>(&oPresent1)) == MH_OK && MH_EnableHook(v1[22]) == MH_OK;
        sc1->Release();
    }
    IDXGISwapChain3* sc3 = nullptr;
    if (SUCCEEDED(sc->QueryInterface(IID_PPV_ARGS(&sc3)))) {
        void** v3 = *reinterpret_cast<void***>(sc3);
        ok += MH_CreateHook(v3[39], &hkResizeBuffers1, reinterpret_cast<void**>(&oResizeBuffers1)) == MH_OK && MH_EnableHook(v3[39]) == MH_OK;
        sc3->Release();
    }
    logf("present hooks %d of 4", ok);
}

void hookSwapChain(IUnknown* sc, bool tearing, bool waitAdded, bool gameWaitable) {
    if (!sc) return;
    ScInfo i;
    i.tearing = tearing;
    i.ownWait = waitAdded;
    if (waitAdded || gameWaitable) {                  // one frame in flight at most
        IDXGISwapChain2* s2 = nullptr;
        if (SUCCEEDED(sc->QueryInterface(IID_PPV_ARGS(&s2)))) {
            s2->SetMaximumFrameLatency(1);
            if (waitAdded) i.waitable = s2->GetFrameLatencyWaitableObject();
            s2->Release();
            logf("latency: 1 frame in flight (%s)", waitAdded ? "OldFeel waits after Present" : "the game's own wait");
        } else i.ownWait = false;
    }
    { std::lock_guard<std::mutex> l(g_mu); g_sc[sc] = i; }
    hookPresentFrom(sc);                              // normally already done by the dummy at start
}

bool wantTearing(DXGI_SWAP_EFFECT e) { return g_cfg.vsyncOff && g_tearingSupported && flipModel(e); }

// flags to add at creation: tearing for vsync_off, the waitable object for low_latency (unless the
// game asked for one itself, then it already waits on it)
UINT creationFlags(DXGI_SWAP_EFFECT e, UINT gameFlags, bool& tear, bool& wait) {
    tear = wantTearing(e);
    wait = g_cfg.lowLatency && flipModel(e) && !(gameFlags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT);
    return (tear ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0) | (wait ? DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT : 0);
}

LRESULT CALLBACK dummyProc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcW(h, m, w, l); }

// A hidden window + D3D11 device + flip swap chain, only to reach dxgi's Present, then thrown away.
void hookPresentNow(IDXGIFactory2* f) {
    WNDCLASSW wc{}; wc.lpfnWndProc = dummyProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"OldFeelDummy";
    RegisterClassW(&wc);
    HWND w = CreateWindowExW(0, wc.lpszClassName, L"", WS_POPUP, 0, 0, 16, 16, nullptr, nullptr, wc.hInstance, nullptr);
    ID3D11Device* dev = nullptr;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, nullptr);
    if (FAILED(hr)) hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, nullptr);
    IDXGISwapChain1* sc = nullptr;
    if (SUCCEEDED(hr) && w) {
        DXGI_SWAP_CHAIN_DESC1 d{}; d.Width = 16; d.Height = 16; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1;
        d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        hr = oCreateForHwnd ? oCreateForHwnd(f, dev, w, &d, nullptr, nullptr, &sc) : f->CreateSwapChainForHwnd(dev, w, &d, nullptr, nullptr, &sc);
    }
    if (sc) { hookPresentFrom(sc); sc->Release(); }
    else logf("present hooks: dummy swap chain failed (%08lx); waiting for the game's", (unsigned long)hr);
    if (dev) dev->Release();
    if (w) DestroyWindow(w);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
}

HRESULT STDMETHODCALLTYPE hkCreateSwapChain(IDXGIFactory* f, IUnknown* dev, DXGI_SWAP_CHAIN_DESC* d, IDXGISwapChain** out) {
    DXGI_SWAP_CHAIN_DESC mine = d ? *d : DXGI_SWAP_CHAIN_DESC{};
    bool tear = false, wait = false;
    UINT add = d ? creationFlags(d->SwapEffect, d->Flags, tear, wait) : 0;
    mine.Flags |= add;
    HRESULT hr = oCreateSwapChain(f, dev, d ? &mine : d, out);
    if (FAILED(hr) && add) { tear = wait = false; hr = oCreateSwapChain(f, dev, d, out); }
    bool gameWait = d && (d->Flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) && g_cfg.lowLatency;
    if (SUCCEEDED(hr) && out) {
        logf("vsync: swap chain created (tearing %s, waitable %s)", tear ? "allowed" : "not added",
             wait ? "added" : gameWait ? "the game's" : "no");
        hookSwapChain(*out, tear, wait, gameWait);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE hkCreateForHwnd(IDXGIFactory2* f, IUnknown* dev, HWND w, const DXGI_SWAP_CHAIN_DESC1* d,
                                          const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fs, IDXGIOutput* o, IDXGISwapChain1** out) {
    DXGI_SWAP_CHAIN_DESC1 mine = d ? *d : DXGI_SWAP_CHAIN_DESC1{};
    bool tear = false, wait = false;
    UINT add = d ? creationFlags(d->SwapEffect, d->Flags, tear, wait) : 0;
    mine.Flags |= add;
    HRESULT hr = oCreateForHwnd(f, dev, w, d ? &mine : d, fs, o, out);
    if (FAILED(hr) && add) { tear = wait = false; hr = oCreateForHwnd(f, dev, w, d, fs, o, out); }
    bool gameWait = d && (d->Flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) && g_cfg.lowLatency;
    if (SUCCEEDED(hr) && out) {
        logf("vsync: swap chain created for window (tearing %s, waitable %s)", tear ? "allowed" : "not added",
             wait ? "added" : gameWait ? "the game's" : "no");
        hookSwapChain(*out, tear, wait, gameWait);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE hkCreateForCoreWindow(IDXGIFactory2* f, IUnknown* dev, IUnknown* w, const DXGI_SWAP_CHAIN_DESC1* d,
                                                IDXGIOutput* o, IDXGISwapChain1** out) {
    DXGI_SWAP_CHAIN_DESC1 mine = d ? *d : DXGI_SWAP_CHAIN_DESC1{};
    bool tear = false, wait = false;
    UINT add = d ? creationFlags(d->SwapEffect, d->Flags, tear, wait) : 0;
    mine.Flags |= add;
    HRESULT hr = oCreateForCoreWindow(f, dev, w, d ? &mine : d, o, out);
    if (FAILED(hr) && add) { tear = wait = false; hr = oCreateForCoreWindow(f, dev, w, d, o, out); }
    bool gameWait = d && (d->Flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) && g_cfg.lowLatency;
    if (SUCCEEDED(hr) && out) {
        logf("vsync: swap chain created for core window (tearing %s, waitable %s)", tear ? "allowed" : "not added",
             wait ? "added" : gameWait ? "the game's" : "no");
        hookSwapChain(*out, tear, wait, gameWait);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE hkCreateForComposition(IDXGIFactory2* f, IUnknown* dev, const DXGI_SWAP_CHAIN_DESC1* d,
                                                 IDXGIOutput* o, IDXGISwapChain1** out) {
    DXGI_SWAP_CHAIN_DESC1 mine = d ? *d : DXGI_SWAP_CHAIN_DESC1{};
    bool tear = false, wait = false;
    UINT add = d ? creationFlags(d->SwapEffect, d->Flags, tear, wait) : 0;
    mine.Flags |= add;
    HRESULT hr = oCreateForComposition(f, dev, d ? &mine : d, o, out);
    if (FAILED(hr) && add) { tear = wait = false; hr = oCreateForComposition(f, dev, d, o, out); }
    bool gameWait = d && (d->Flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) && g_cfg.lowLatency;
    if (SUCCEEDED(hr) && out) {
        logf("vsync: swap chain created for composition (tearing %s, waitable %s)", tear ? "allowed" : "not added",
             wait ? "added" : gameWait ? "the game's" : "no");
        hookSwapChain(*out, tear, wait, gameWait);
    }
    return hr;
}

} // namespace

int installVsync() {
    IDXGIFactory2* f = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) { logf("vsync: no DXGI factory"); return 0; }
    IDXGIFactory5* f5 = nullptr;
    if (SUCCEEDED(f->QueryInterface(IID_PPV_ARGS(&f5)))) {
        BOOL allow = FALSE;
        g_tearingSupported = SUCCEEDED(f5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allow, sizeof(allow))) && allow;
        f5->Release();
    }
    void** vt = *reinterpret_cast<void***>(f);
    int ok = 0;
    ok += MH_CreateHook(vt[10], &hkCreateSwapChain, reinterpret_cast<void**>(&oCreateSwapChain)) == MH_OK;
    ok += MH_CreateHook(vt[15], &hkCreateForHwnd, reinterpret_cast<void**>(&oCreateForHwnd)) == MH_OK;
    ok += MH_CreateHook(vt[16], &hkCreateForCoreWindow, reinterpret_cast<void**>(&oCreateForCoreWindow)) == MH_OK;
    ok += MH_CreateHook(vt[24], &hkCreateForComposition, reinterpret_cast<void**>(&oCreateForComposition)) == MH_OK;
    hookPresentNow(f);                                // FPS counter + vsync_off also when injected later
    f->Release();
    logf("vsync: tearing %s by this PC, %d of 4 factory hooks (vsync_off=%d)",
         g_tearingSupported ? "supported" : "NOT supported", ok, g_cfg.vsyncOff);
    return ok;
}
