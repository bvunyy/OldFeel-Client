// Performance tweaks applied to the game process while it runs (nothing in the game's own settings):
//   perf_boost  high CPU priority, no power throttling (EcoQoS off, so Windows keeps the game's
//               threads on the fast cores), high GPU scheduling priority, 1 ms timer resolution
//   perf_power  Windows "Best performance" power mode while the game runs; the previous mode is
//               written to power_restore.txt next to the DLL so the client can put it back if the
//               game closes or is killed (the client restores it once the game is gone)
#include "perf.h"
#include <windows.h>
#include <timeapi.h>
#include <cstdio>
#include <string>
#include "config.h"
#include "log.h"

#pragma comment(lib, "winmm.lib")

namespace {

bool g_boost = false, g_power = false;
GUID g_prevOverlay{};
std::wstring g_restoreFile;

// Best performance power mode overlay
const GUID OVERLAY_BEST = { 0xded574b5, 0x45a0, 0x4f42, { 0x87, 0x37, 0x46, 0x34, 0x5c, 0x09, 0xc2, 0x38 } };

using GetOverlay_t = DWORD(WINAPI*)(GUID*);
using SetOverlay_t = DWORD(WINAPI*)(GUID);
using GpuPrio_t = LONG(APIENTRY*)(HANDLE, int);

GetOverlay_t g_getOverlay = nullptr;
SetOverlay_t g_setOverlay = nullptr;

void throttling(bool off) {
    PROCESS_POWER_THROTTLING_STATE s{};
    s.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    s.ControlMask = off ? PROCESS_POWER_THROTTLING_EXECUTION_SPEED : 0;   // 0 = let Windows decide again
    s.StateMask = 0;
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &s, sizeof(s));
}

void gpuPriority(int cls) {
    if (auto f = (GpuPrio_t)GetProcAddress(GetModuleHandleW(L"gdi32.dll"), "D3DKMTSetProcessSchedulingPriorityClass"))
        f(GetCurrentProcess(), cls);   // 2 normal, 4 high
}

void setBoost(bool on) {
    if (on == g_boost) return;
    g_boost = on;
    SetPriorityClass(GetCurrentProcess(), on ? HIGH_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS);
    throttling(on);
    gpuPriority(on ? 4 : 2);
    if (on) timeBeginPeriod(1); else timeEndPeriod(1);
    logf("perf: priority boost %s", on ? "on" : "off");
}

void setPower(bool on) {
    if (on == g_power) return;
    GetOverlay_t get = g_getOverlay;
    SetOverlay_t set = g_setOverlay;
    if (!get || !set) { logf("perf: power mode switching not available on this Windows"); g_power = on; return; }
    if (on) {
        // a file left by a game that crashed still holds the user's own mode: keep that one
        bool kept = false;
        if (FILE* f = _wfopen(g_restoreFile.c_str(), L"rb")) { kept = fread(&g_prevOverlay, sizeof(GUID), 1, f) == 1; fclose(f); }
        if (!kept) {
            if (get(&g_prevOverlay) != ERROR_SUCCESS) g_prevOverlay = GUID{};
            if (FILE* f = _wfopen(g_restoreFile.c_str(), L"wb")) { fwrite(&g_prevOverlay, sizeof(GUID), 1, f); fclose(f); }
        }
        DWORD r = set(OVERLAY_BEST);
        logf("perf: best performance power mode %s", r == ERROR_SUCCESS ? "on" : "failed");
    } else {
        set(g_prevOverlay);
        DeleteFileW(g_restoreFile.c_str());
        logf("perf: power mode restored");
    }
    g_power = on;
}

} // namespace

void perfInit(HMODULE self) {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(self, p, MAX_PATH);
    std::wstring dir(p);
    dir = dir.substr(0, dir.find_last_of(L"\\/") + 1);
    g_restoreFile = dir + L"power_restore.txt";
    if (HMODULE m = LoadLibraryW(L"powrprof.dll")) {
        g_getOverlay = (GetOverlay_t)GetProcAddress(m, "PowerGetActualOverlayScheme");
        g_setOverlay = (SetOverlay_t)GetProcAddress(m, "PowerSetActiveOverlayScheme");
    }
    perfTick();
}

void perfTick() {
    setBoost(g_cfg.perfBoost);
    setPower(g_cfg.perfPower);
}

