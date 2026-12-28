// Every 5 seconds while you play: how much the network cards receive, and how fast the CPU runs.
// Findings are shown once in the game's corner (overlayNotice) and written to pc_watch.txt next to
// the DLL, which the client's PC check reads. Nothing is changed and nothing leaves the PC.
#include <winsock2.h>
#include <windows.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <pdh.h>
#include <tlhelp32.h>
#include <cstdio>
#include <map>
#include <string>
#include "config.h"
#include "display.h"
#include "log.h"
#include "overlay.h"
#include "pcwatch.h"
#include "pcwatch_logic.h"

#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "pdh.lib")

namespace {

std::wstring g_file;

unsigned long long received() {                    // bytes in, over the real network cards that are up
    MIB_IF_TABLE2* t = nullptr;
    if (GetIfTable2(&t) != NO_ERROR) return 0;
    unsigned long long sum = 0;
    for (ULONG i = 0; i < t->NumEntries; i++) {
        const MIB_IF_ROW2& r = t->Table[i];
        if (r.InterfaceAndOperStatusFlags.HardwareInterface && r.OperStatus == IfOperStatusUp &&
            (r.Type == IF_TYPE_ETHERNET_CSMACD || r.Type == IF_TYPE_IEEE80211)) sum += r.InOctets;
    }
    FreeMibTable(t);
    return sum;
}

unsigned long long ownTransfer() {                 // socket traffic is counted under "other"
    IO_COUNTERS c{};
    GetProcessIoCounters(GetCurrentProcess(), &c);
    return c.OtherTransferCount;
}

// programs that download on their own; the busiest one is named in the warning
struct Known { const wchar_t* exe; const wchar_t* name; };
const Known DOWNLOADERS[] = {
    { L"steam.exe", L"Steam" }, { L"EpicGamesLauncher.exe", L"Epic Games" }, { L"Battle.net.exe", L"Battle.net" },
    { L"Agent.exe", L"Battle.net" }, { L"EADesktop.exe", L"EA app" }, { L"EABackgroundService.exe", L"EA app" },
    { L"upc.exe", L"Ubisoft Connect" }, { L"RiotClientServices.exe", L"Riot Client" }, { L"GalaxyClient.exe", L"GOG Galaxy" },
    { L"XboxPcApp.exe", L"Xbox app" }, { L"OneDrive.exe", L"OneDrive" }, { L"GoogleDriveFS.exe", L"Google Drive" },
    { L"Dropbox.exe", L"Dropbox" }, { L"qbittorrent.exe", L"qBittorrent" }, { L"chrome.exe", L"Chrome" },
    { L"msedge.exe", L"Edge" }, { L"firefox.exe", L"Firefox" }, { L"opera.exe", L"Opera" }, { L"brave.exe", L"Brave" },
    { L"Discord.exe", L"Discord" },
};

std::map<std::wstring, unsigned long long> programTransfers() {
    std::map<std::wstring, unsigned long long> out;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return out;
    PROCESSENTRY32W e{ sizeof(e) };
    for (BOOL ok = Process32FirstW(s, &e); ok; ok = Process32NextW(s, &e))
        for (const auto& k : DOWNLOADERS)
            if (_wcsicmp(e.szExeFile, k.exe) == 0)
                if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID)) {
                    IO_COUNTERS c{};
                    if (GetProcessIoCounters(p, &c)) out[k.name] += c.OtherTransferCount + c.WriteTransferCount;
                    CloseHandle(p);
                }
    CloseHandle(s);
    return out;
}

std::string utf8(const std::wstring& w) {
    std::string o(WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), o.data(), (int)o.size(), nullptr, nullptr);
    return o;
}

void writeResults(double seconds, const std::wstring& net, const std::wstring& heat) {
    if (FILE* f = _wfopen(g_file.c_str(), L"wb")) {
        fprintf(f, "minutes=%d\nnet=%s\nheat=%s\n", (int)(seconds / 60), utf8(net).c_str(), utf8(heat).c_str());
        fclose(f);
    }
}

DWORD WINAPI thread(LPVOID) {
    PDH_HQUERY q = nullptr;
    PDH_HCOUNTER speed = nullptr, load = nullptr;
    DownloadDetector downloads;
    SlowdownDetector slowdown;
    std::wstring net, heat;
    std::map<std::wstring, unsigned long long> programs;
    unsigned long long in0 = 0, own0 = 0;
    ULONGLONG t0 = 0, saved = 0;
    double watched = 0;

    for (;;) {
        Sleep(t0 ? 5000 : 1000);
        if (!g_cfg.pcWatch || !gameInFront() || !screenRefresh()) { t0 = 0; continue; }   // off, away, or not showing yet
        if (!q) {
            if (PdhOpenQueryW(nullptr, 0, &q) == ERROR_SUCCESS) {
                PdhAddEnglishCounterW(q, L"\\Processor Information(_Total)\\% Processor Performance", 0, &speed);
                PdhAddEnglishCounterW(q, L"\\Processor Information(_Total)\\% Processor Time", 0, &load);
            }
            logf("watch: on (cpu speed counter %s)", speed ? "found" : "missing");
        }
        ULONGLONG t = GetTickCount64();
        unsigned long long in = received(), own = ownTransfer();
        auto progs = programTransfers();
        bool counters = q && PdhCollectQueryData(q) == ERROR_SUCCESS;
        if (t0) {
            double dt = (t - t0) / 1000.0;
            watched += dt;
            double rate = in >= in0 ? (in - in0) / dt : 0, mine = own >= own0 ? (own - own0) / dt : 0;
            if (downloads.feed(rate, mine, dt)) {
                std::wstring who; double best = 5e5;
                for (const auto& p : progs) {
                    auto b = programs.find(p.first);
                    double r = b != programs.end() && p.second >= b->second ? (p.second - b->second) / dt : 0;
                    if (r > best) { best = r; who = p.first; }
                }
                wchar_t mb[32]; swprintf(mb, 32, L" (%.0f Mbit/s)", (rate - mine) * 8 / 1e6);
                net = (who.empty() ? std::wstring(L"Something") : who) + L" was downloading" + mb;
                overlayNotice((who.empty() ? std::wstring(L"Something") : who) + L" is downloading" + mb + L": may cause lag");
                logf("watch: %s", utf8(net).c_str());
                writeResults(watched, net, heat);
            }
            PDH_FMT_COUNTERVALUE a{}, b{};
            if (counters && speed && load && PdhGetFormattedCounterValue(speed, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, nullptr, &a) == ERROR_SUCCESS &&
                PdhGetFormattedCounterValue(load, PDH_FMT_DOUBLE, nullptr, &b) == ERROR_SUCCESS) {
                if (g_cfg.diag) logf("watch: cpu %.0f%% speed, %.0f%% load, net %.2f MB/s (game %.2f)", a.doubleValue, b.doubleValue, rate / 1e6, mine / 1e6);
                if (slowdown.feed(a.doubleValue, b.doubleValue, dt) && heat.empty()) {
                    heat = L"The CPU slowed down by " + std::to_wstring(slowdown.percentSlower()) + L"% while playing";
                    overlayNotice(heat + L": check cooling");
                    logf("watch: %s", utf8(heat).c_str());
                    writeResults(watched, net, heat);
                }
            }
            if (t - saved > 60000) { writeResults(watched, net, heat); saved = t; }
        }
        t0 = t; in0 = in; own0 = own; programs = std::move(progs);
    }
}

} // namespace

void startPcWatch(HMODULE self) {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(self, p, MAX_PATH);
    std::wstring dir(p);
    g_file = dir.substr(0, dir.find_last_of(L"\\/") + 1) + L"pc_watch.txt";
    if (HANDLE t = CreateThread(nullptr, 0, thread, nullptr, 0, nullptr)) CloseHandle(t);
}
