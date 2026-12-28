#include "winperf.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

namespace {

struct Val { const wchar_t* key; const wchar_t* name; };
const Val GAMEBAR[] = {
    { L"System\\GameConfigStore", L"GameDVR_Enabled" },                                         // capture hooks
    { L"Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR", L"AppCaptureEnabled" },           // captures
    { L"Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR", L"HistoricalCaptureEnabled" },    // background recording
};

long readDword(const wchar_t* key, const wchar_t* name) {   // -1 = missing
    DWORD v = 0, size = sizeof(v);
    if (RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_DWORD, nullptr, &v, &size) != ERROR_SUCCESS) return -1;
    return (long)v;
}

void writeDword(const wchar_t* key, const wchar_t* name, long v) {
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) != ERROR_SUCCESS) return;
    if (v < 0) RegDeleteValueW(k, name);
    else { DWORD d = (DWORD)v; RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE*)&d, sizeof(d)); }
    RegCloseKey(k);
}

} // namespace

bool gameBarCaptureOff() {
    return readDword(GAMEBAR[0].key, GAMEBAR[0].name) == 0 && readDword(GAMEBAR[1].key, GAMEBAR[1].name) == 0;
}

std::string turnGameBarCaptureOff() {
    std::string prev;
    for (const auto& v : GAMEBAR) {
        prev += (prev.empty() ? "" : ",") + std::to_string(readDword(v.key, v.name));
        writeDword(v.key, v.name, 0);
    }
    return prev;
}

void restoreGameBarCapture(const std::string& prev) {
    std::stringstream ss(prev);
    std::string item;
    size_t i = 0;
    while (std::getline(ss, item, ',') && i < 3) {
        long v = -1;
        try { v = std::stol(item); } catch (...) {}
        writeDword(GAMEBAR[i].key, GAMEBAR[i].name, v);
        i++;
    }
    if (i == 0) for (const auto& v : GAMEBAR) writeDword(v.key, v.name, 1);   // nothing remembered: Windows' defaults
}

bool windowsGameModeOn() {
    return readDword(L"Software\\Microsoft\\GameBar", L"AutoGameModeEnabled") != 0;   // missing = on
}

bool restorePowerModeIfGameGone(const std::filesystem::path& dir, bool gameRunning) {
    if (gameRunning) return false;
    std::filesystem::path f = dir / L"power_restore.txt";
    std::ifstream in(f, std::ios::binary);
    if (!in) return false;
    GUID g{};
    in.read(reinterpret_cast<char*>(&g), sizeof(g));
    bool ok = in.gcount() == sizeof(g);
    in.close();
    if (ok) {
        using SetOverlay_t = DWORD(WINAPI*)(GUID);
        if (HMODULE m = LoadLibraryW(L"powrprof.dll"))
            if (auto set = (SetOverlay_t)GetProcAddress(m, "PowerSetActiveOverlayScheme")) set(g);
    }
    std::error_code ec;
    std::filesystem::remove(f, ec);
    return ok;
}

std::vector<ScreenSize> smallerScreenSizes() {
    std::vector<ScreenSize> out;
    DEVMODEW cur{}; cur.dmSize = sizeof(cur);
    if (!EnumDisplaySettingsW(nullptr, ENUM_REGISTRY_SETTINGS, &cur) || !cur.dmPelsHeight) return out;
    double shape = double(cur.dmPelsWidth) / cur.dmPelsHeight;
    DEVMODEW m{}; m.dmSize = sizeof(m);
    for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &m); i++) {
        int w = (int)m.dmPelsWidth, h = (int)m.dmPelsHeight;
        if (h < 600 || h >= (int)cur.dmPelsHeight || m.dmBitsPerPel != cur.dmBitsPerPel) continue;
        if (std::fabs(double(w) / h / shape - 1) > 0.01) continue;
        int hz = (int)m.dmDisplayFrequency;
        auto it = std::find_if(out.begin(), out.end(), [&](const ScreenSize& s) { return s.w == w && s.h == h; });
        if (it == out.end()) out.push_back({ w, h, hz });
        else it->hz = std::max(it->hz, hz);
    }
    std::sort(out.begin(), out.end(), [](const ScreenSize& a, const ScreenSize& b) { return a.w > b.w; });
    if (out.size() > 8) out.resize(8);
    return out;
}

bool restoreScreenIfGameGone(const std::filesystem::path& dir, bool gameRunning) {
    if (gameRunning) return false;
    std::filesystem::path f = dir / L"resolution_restore.txt";
    std::ifstream in(f, std::ios::binary);
    if (!in) return false;
    wchar_t device[33] = L"";
    in.read(reinterpret_cast<char*>(device), sizeof(wchar_t) * 32);
    in.close();
    DEVMODEW cur{}, saved{}; cur.dmSize = saved.dmSize = sizeof(DEVMODEW);
    if (device[0] && EnumDisplaySettingsW(device, ENUM_CURRENT_SETTINGS, &cur) && EnumDisplaySettingsW(device, ENUM_REGISTRY_SETTINGS, &saved) &&
        (cur.dmPelsWidth != saved.dmPelsWidth || cur.dmPelsHeight != saved.dmPelsHeight))
        ChangeDisplaySettingsExW(device, nullptr, nullptr, 0, nullptr);
    std::error_code ec;
    std::filesystem::remove(f, ec);
    return true;
}
