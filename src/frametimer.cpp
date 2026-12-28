#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <cstdio>
#include <string>
#include <vector>
#include "config.h"
#include "display.h"
#include "framelimit.h"
#include "frametimer.h"
#include "frametimer_report.h"
#include "frametimer_zones.h"
#include "log.h"
#include "overlay.h"
#include "zonehooks.h"

#pragma comment(lib, "pdh.lib")

namespace {

using namespace zones;

std::wstring g_dir;
ZoneInfo g_info[MAX];

void hookAll() {
    ULONGLONG t0 = GetTickCount64();
    std::vector<int> ids;
    for (const auto& z : TIMED_ZONES) ids.push_back(z.id);
    auto ok = hookZones(ids);
    int hooked = 0;
    for (size_t i = 0; i < ids.size(); i++) {
        const TimedZone& z = TIMED_ZONES[i];
        g_info[z.id] = { z.label, z.countOnly, z.wait, ok[i] };
        hooked += ok[i];
    }
    g_info[ZONE_PRESENT] = { "Showing the picture (Present)", false, false, true };
    g_info[ZONE_OLDFEEL_WAIT] = { "OldFeel waiting (FPS cap, low latency)", false, false, true };
    if (g_info[ZONE_LOOP].found) g_loopZone = ZONE_LOOP;
    logf("frametimer: %d of %zu parts of the game timed, ready in %llu ms", hooked, ids.size(), GetTickCount64() - t0);
}

// How busy the graphics card's 3D engine is with this game, like Task Manager shows it.
class GpuLoad {
public:
    double read() {
        if (!q_) {
            wchar_t path[128];
            swprintf(path, 128, L"\\GPU Engine(pid_%lu_*engtype_3D)\\Utilization Percentage", GetCurrentProcessId());
            if (PdhOpenQueryW(nullptr, 0, &q_) != ERROR_SUCCESS || PdhAddEnglishCounterW(q_, path, 0, &c_) != ERROR_SUCCESS) c_ = nullptr;
        }
        if (!c_ || PdhCollectQueryData(q_) != ERROR_SUCCESS) return -1;
        DWORD size = 0, n = 0;
        if (PdhGetFormattedCounterArrayW(c_, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &n, nullptr) != (PDH_STATUS)PDH_MORE_DATA) return -1;
        std::vector<char> buf(size);
        auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buf.data());
        if (PdhGetFormattedCounterArrayW(c_, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &n, items) != ERROR_SUCCESS) return -1;
        double best = 0;                                      // several queues can exist; the busiest one is the limit
        for (DWORD i = 0; i < n; i++) if (items[i].FmtValue.CStatus == ERROR_SUCCESS) best = std::max(best, items[i].FmtValue.doubleValue);
        return n ? std::min(best, 100.0) : -1;
    }
private:
    PDH_HQUERY q_ = nullptr;
    PDH_HCOUNTER c_ = nullptr;
};

struct Snapshot { int64_t at = 0, total[MAX], self[MAX], calls[MAX]; };
Snapshot snap() {
    Snapshot s;
    s.at = ticks();
    for (int i = 0; i < MAX; i++) { s.total[i] = g_totals.total[i]; s.self[i] = g_totals.self[i]; s.calls[i] = g_totals.calls[i]; }
    return s;
}

void writeText(const std::wstring& name, const std::string& text) {      // whole file or nothing
    std::wstring tmp = g_dir + name + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return;
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
    MoveFileExW(tmp.c_str(), (g_dir + name).c_str(), MOVEFILE_REPLACE_EXISTING);
}

void writeReport(const std::vector<Second>& all) {
    std::vector<Spike> spikes;
    { std::lock_guard<std::mutex> l(g_spikeMu); spikes = g_spikes; }
    static int64_t under[MAX][MAX + 1];
    for (int i = 0; i < MAX; i++) for (int p = 0; p <= MAX; p++) under[i][p] = g_totals.under[i][p];
    Limits l;
    l.cap = capRate(g_cfg.fpsCap, screenRefresh());
    l.vsync = !g_cfg.vsyncOff;
    l.refresh = screenRefresh();
    char head[256];
    snprintf(head, sizeof(head), "OLDFEEL FRAME TIMER\nSettings: VSync %s, FPS cap %s, low latency %s, priority boost %s\n",
             g_cfg.vsyncOff ? "off" : "left to the game", l.cap > 0 ? std::to_string((int)l.cap).c_str() : "off",
             g_cfg.lowLatency ? "on" : "off", g_cfg.perfBoost ? "on" : "off");
    writeText(L"frame_timer.txt", report(all, spikes, g_info, under, l, g_loopZone, head));
}

DWORD WINAPI thread(LPVOID) {
    while (!g_cfg.frameTimer) Sleep(1000);
    hookAll();
    // the recording before this one is kept once
    for (const wchar_t* n : { L"frame_timer.txt", L"frame_timer.csv" }) {
        std::wstring p = g_dir + n, prev = p;
        prev.insert(prev.size() - 4, L"_previous");
        MoveFileExW(p.c_str(), prev.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    FILE* csv = _wfopen((g_dir + L"frame_timer.csv").c_str(), L"wb");
    if (csv) {
        fprintf(csv, "second,fps,gpu_percent");
        for (const auto& i : g_info) if (i.name && !i.countOnly) fprintf(csv, ",\"%s (ms/s)\"", i.name);
        for (const auto& i : g_info) if (i.name) fprintf(csv, ",\"%s (per s)\"", i.name);
        fprintf(csv, "\n");
    }
    GpuLoad gpu;
    std::vector<Second> all;
    bool told = false;
    g_t0 = ticks();
    Snapshot a{};
    bool have = false;
    ULONGLONG written = GetTickCount64();
    for (;;) {
        Sleep(1000);
        g_on = g_cfg.frameTimer;
        if (!g_cfg.frameTimer) { have = false; continue; }
        Snapshot b = snap();
        double load = gpu.read();
        // only seconds spent in a world with the game in front count
        const int marker = g_info[ZONE_PLAY_SCREEN].found ? ZONE_PLAY_SCREEN : ZONE_PRESENT;
        if (have && gameInFront() && b.calls[marker] - a.calls[marker] > 5) {
            Second s;
            const double k = msPerTick();
            s.at = (b.at - g_t0) * k / 1000;
            s.len = (b.at - a.at) * k / 1000;
            s.gpu = load;
            for (int i = 0; i < MAX; i++) {
                s.total[i] = (b.total[i] - a.total[i]) * k; s.self[i] = (b.self[i] - a.self[i]) * k;
                s.calls[i] = double(b.calls[i] - a.calls[i]);
            }
            s.frames = s.calls[ZONE_PRESENT];
            s.turns = s.calls[ZONE_LOOP];
            if (all.size() < 4 * 3600) all.push_back(s);
            if (csv) {
                fprintf(csv, "%.0f,%.0f,%.0f", s.at, s.fps(), s.gpu);
                for (int i = 0; i < MAX; i++) if (g_info[i].name && !g_info[i].countOnly) fprintf(csv, ",%.2f", s.self[i]);
                for (int i = 0; i < MAX; i++) if (g_info[i].name) fprintf(csv, ",%.0f", s.calls[i]);
                fprintf(csv, "\n");
            }
            if (!told) { overlayNotice(L"Frame timer: recording. Play as usual."); told = true; }
        }
        a = b; have = true;
        if (GetTickCount64() - written > 10000 && !all.empty()) {
            writeReport(all);
            if (csv) fflush(csv);
            written = GetTickCount64();
        }
    }
}

} // namespace

void startFrameTimer(HMODULE self) {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(self, p, MAX_PATH);
    std::wstring dir(p);
    g_dir = dir.substr(0, dir.find_last_of(L"\\/") + 1);
    if (HANDLE t = CreateThread(nullptr, 0, thread, nullptr, 0, nullptr)) CloseHandle(t);
}
