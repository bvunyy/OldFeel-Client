#include "winperf.h"
#include <windows.h>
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
