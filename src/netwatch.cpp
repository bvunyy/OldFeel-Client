#include "netwatch.h"
#include <filesystem>
#include <mutex>
#include "../shared/netcheck.h"
#include "../shared/steadywifi.h"
#include "config.h"
#include "display.h"
#include "log.h"
#include "overlay.h"

static std::filesystem::path g_dir;
static std::mutex g_mu;
static std::wstring g_line;

static DWORD WINAPI thread(LPVOID) {
    // never destroyed: their threads run until the game closes
    static Pinger& router = *new Pinger(1000, 30);
    static Pinger& internet = *new Pinger(1000, 30);
    Route route;
    ULONGLONG warned = 0;
    for (int n = 0;; n++) {
        if (n % 5 == 0) {
            std::string what = steadyWifiTick(g_dir, g_cfg.steadyWifi);
            if (!what.empty()) logf("%s", what.c_str());
        }
        const bool on = g_cfg.netCounter && gameInFront();
        if (on && n % 5 == 0) route = currentRoute();
        router.set(on && route.ok ? route.router : 0);
        internet.set(on ? PUBLIC_ADDRESS : 0);
        std::wstring line;
        if (on) {
            PingStats r = pingStats(router.results()), i = pingStats(internet.results());
            line = netLine(r, i);
            NetVerdict v = judge(r, i);
            if (i.sent >= 15 && (v == NetVerdict::Home || v == NetVerdict::Beyond) && i.answers() && (!warned || GetTickCount64() - warned > 180000)) {
                warned = GetTickCount64();
                overlayNotice(v == NetVerdict::Home ? (route.wifi ? L"Lag from your Wi-Fi, not your FPS" : L"Lag from your home network, not your FPS")
                                                    : L"Lag from your internet connection, not your PC");
                logf("net: %s; router usual %d worst %d lost %d/%d, internet usual %d worst %d lost %d/%d", v == NetVerdict::Home ? "home network" : "internet",
                     r.usual, r.worst, r.lost, r.sent, i.usual, i.worst, i.lost, i.sent);
            }
        }
        { std::lock_guard<std::mutex> l(g_mu); g_line = line; }
        Sleep(1000);
    }
}

std::wstring netCounterLine() { std::lock_guard<std::mutex> l(g_mu); return g_line; }

void startNetWatch(HMODULE self) {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(self, p, MAX_PATH);
    g_dir = std::filesystem::path(p).parent_path();
    if (HANDLE t = CreateThread(nullptr, 0, thread, nullptr, 0, nullptr)) CloseHandle(t);
}
