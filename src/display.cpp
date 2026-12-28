// play_resolution uses CDS_FULLSCREEN, Windows' temporary mode: it isn't saved to the user's display
// settings and Windows undoes it when this process ends, crash included. resolution_restore.txt (the
// screen's device name) is a second safety net: the client puts the screen back if it's still there
// once the game is gone.
#include "display.h"
#include <atomic>
#include <cstdlib>
#include <string>
#include "config.h"
#include "framelimit.h"
#include "log.h"

namespace {

std::atomic<int> g_refresh{ 0 };
std::atomic<bool> g_front{ true }, g_tabbedOut{ false };
std::wstring g_marker;
bool g_testFront = false, g_dryRun = false;    // OLDFEEL_FPS_TEST / OLDFEEL_DISPLAY_DRYRUN (testing)
int g_testFrontTicks = 0;                      // OLDFEEL_FRONT_TEST=<seconds in front, then behind> (testing)

int g_reqW = 0, g_reqH = 0;                    // the request that was last handled
bool g_applied = false;
std::wstring g_device;                         // the screen that was switched
int g_fixWindowIn = 0;                         // ticks until the game window is checked against the new size

bool monitorOf(HWND w, MONITORINFOEXW& mi) {
    mi.cbSize = sizeof(mi);
    return GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi) != 0;
}

bool sameRect(const RECT& a, const RECT& b) { return EqualRect(&a, &b) != 0; }

void restoreScreen() {
    if (!g_applied) return;
    LONG r = g_dryRun ? DISP_CHANGE_SUCCESSFUL : ChangeDisplaySettingsExW(g_device.c_str(), nullptr, nullptr, 0, nullptr);
    logf("display: resolution put back (%ld)", r);
    if (r == DISP_CHANGE_SUCCESSFUL) DeleteFileW(g_marker.c_str());
    g_applied = false;
}

void switchScreen(HWND root, int w, int h) {
    MONITORINFOEXW mi{};
    if (!monitorOf(root, mi)) return;
    DEVMODEW cur{}; cur.dmSize = sizeof(cur);
    if (!EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &cur)) return;
    if ((int)cur.dmPelsWidth == w && (int)cur.dmPelsHeight == h) return;

    // that size at the refresh rate in use now, else the highest it offers
    DEVMODEW best{};
    DEVMODEW m{}; m.dmSize = sizeof(m);
    for (DWORD i = 0; EnumDisplaySettingsW(mi.szDevice, i, &m); i++) {
        if ((int)m.dmPelsWidth != w || (int)m.dmPelsHeight != h || m.dmBitsPerPel != cur.dmBitsPerPel) continue;
        if (m.dmDisplayFlags & DM_INTERLACED) continue;
        bool same = m.dmDisplayFrequency == cur.dmDisplayFrequency, bestSame = best.dmDisplayFrequency == cur.dmDisplayFrequency;
        if (!best.dmSize || (same && !bestSame) || (!bestSame && m.dmDisplayFrequency > best.dmDisplayFrequency)) best = m;
    }
    if (!best.dmSize) { logf("display: this screen has no %dx%d mode, left alone", w, h); return; }
    best.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL | DM_DISPLAYFREQUENCY;
    LONG t = ChangeDisplaySettingsExW(mi.szDevice, &best, nullptr, CDS_TEST, nullptr);
    if (t != DISP_CHANGE_SUCCESSFUL) { logf("display: %dx%d refused by the driver (%ld), left alone", w, h, t); return; }

    RECT wr{}; GetWindowRect(root, &wr);
    bool wasFull = sameRect(wr, mi.rcMonitor);
    g_device = mi.szDevice;
    if (FILE* f = _wfopen(g_marker.c_str(), L"wb")) { fwrite(g_device.data(), sizeof(wchar_t), g_device.size(), f); fclose(f); }
    LONG r = g_dryRun ? DISP_CHANGE_SUCCESSFUL : ChangeDisplaySettingsExW(mi.szDevice, &best, nullptr, CDS_FULLSCREEN, nullptr);
    g_applied = r == DISP_CHANGE_SUCCESSFUL;
    if (!g_applied) DeleteFileW(g_marker.c_str());
    if (wasFull) g_fixWindowIn = 10;
    logf("display: %lux%lu -> %dx%d @ %lu Hz (%ld%s)", cur.dmPelsWidth, cur.dmPelsHeight, w, h, best.dmDisplayFrequency, r,
         g_dryRun ? ", dry run" : "");
}

} // namespace

void displayInit(HMODULE self) {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(self, p, MAX_PATH);
    std::wstring dir(p);
    g_marker = dir.substr(0, dir.find_last_of(L"\\/") + 1) + L"resolution_restore.txt";
    g_testFront = GetEnvironmentVariableW(L"OLDFEEL_FPS_TEST", nullptr, 0) > 0;
    wchar_t secs[8];
    if (GetEnvironmentVariableW(L"OLDFEEL_FRONT_TEST", secs, 8)) g_testFrontTicks = _wtoi(secs) * 10;
    g_dryRun = GetEnvironmentVariableW(L"OLDFEEL_DISPLAY_DRYRUN", nullptr, 0) > 0;
}

void displayTick(HWND root) {
    static int n = 0;
    static FrontTracker track;
    if (!root || !IsWindow(root)) { restoreScreen(); g_reqW = g_reqH = 0; g_front = true; g_tabbedOut = false; return; }

    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    bool front = g_testFront || pid == GetCurrentProcessId();
    if (g_testFrontTicks) front = n < g_testFrontTicks;
    track.feed(front);
    if (track.tabbedOut != g_tabbedOut && g_cfg.bgLimit) logf("display: %s", track.tabbedOut ? "tabbed out, 30 FPS" : "back in front, full speed");
    g_front = track.inFront;
    g_tabbedOut = track.tabbedOut;

    if (n++ % 10 == 0) {
        MONITORINFOEXW mi{};
        DEVMODEW cur{}; cur.dmSize = sizeof(cur);
        if (monitorOf(root, mi) && EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &cur) && cur.dmDisplayFrequency > 1)
            g_refresh = (int)cur.dmDisplayFrequency;
    }

    int w = g_cfg.playResW, h = g_cfg.playResH;
    if (w != g_reqW || h != g_reqH) {
        restoreScreen();
        if (!w || !h) { g_reqW = w; g_reqH = h; }
        else if (front) { switchScreen(root, w, h); g_reqW = w; g_reqH = h; }   // wait until the game is in front
    }
    // a full-screen window that didn't follow the new size by itself
    if (g_fixWindowIn && --g_fixWindowIn == 0) {
        MONITORINFOEXW mi{}; RECT wr{};
        if (monitorOf(root, mi) && GetWindowRect(root, &wr) && !sameRect(wr, mi.rcMonitor)) {
            const RECT& r = mi.rcMonitor;
            SetWindowPos(root, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                         SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
            logf("display: game window fitted to the new size");
        }
    }
}

int screenRefresh() { return g_refresh; }
bool gameInFront() { return g_front; }
bool gameTabbedOut() { return g_tabbedOut; }
