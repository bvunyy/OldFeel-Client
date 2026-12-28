#include "lowend.h"
#include <windows.h>
#include <d3d11_3.h>
#include <dxgi.h>
#include <algorithm>
#include <cmath>
#include <sstream>

PcInfo readPc() {
    PcInfo pc;
    IDXGIFactory1* f = nullptr;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) {
        IDXGIAdapter1* a = nullptr;
        for (UINT i = 0; f->EnumAdapters1(i, &a) == S_OK; i++) {
            DXGI_ADAPTER_DESC1 d{};
            a->GetDesc1(&d);
            if (!(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && d.VendorId != 0x1414) {       // 1414 = Microsoft's software renderer
                Gpu g{ d.Description, d.DedicatedVideoMemory / 1073741824.0, false };
                ID3D11Device* dev = nullptr;
                if (SUCCEEDED(D3D11CreateDevice(a, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, nullptr))) {
                    D3D11_FEATURE_DATA_D3D11_OPTIONS2 o{};
                    if (SUCCEEDED(dev->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS2, &o, sizeof(o)))) g.integrated = o.UnifiedMemoryArchitecture;
                    dev->Release();
                    // the same card can be listed twice (once per driver or virtual screen)
                    if (std::none_of(pc.gpus.begin(), pc.gpus.end(), [&](const Gpu& x) { return x.name == g.name; })) pc.gpus.push_back(g);
                }
            }
            a->Release();
        }
        f->Release();
    }
    ULONGLONG kb = 0;
    if (GetPhysicallyInstalledSystemMemory(&kb)) pc.ramGB = kb / 1048576.0;
    pc.threads = (int)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    DEVMODEW m{}; m.dmSize = sizeof(m);
    if (EnumDisplaySettingsW(nullptr, ENUM_REGISTRY_SETTINGS, &m)) { pc.w = (int)m.dmPelsWidth; pc.h = (int)m.dmPelsHeight; pc.hz = (int)m.dmDisplayFrequency; }
    SYSTEM_POWER_STATUS p{};
    pc.onBattery = GetSystemPowerStatus(&p) && p.ACLineStatus == 0;
    return pc;
}

LowEndPlan planLowEnd(const PcInfo& pc, const std::vector<ScreenSize>& sizes) {
    LowEndPlan p;
    p.ini = { { "light_effects", "1" }, { "perf_boost", "1" }, { "perf_power", "1" }, { "bg_limit", "1" }, { "vsync_off", "1" } };

    const Gpu* best = nullptr;                               // a separate card beats a built-in one, then more memory
    bool builtIn = false, separate = false;
    for (const auto& g : pc.gpus) {
        (g.integrated ? builtIn : separate) = true;
        if (!best || (best->integrated && !g.integrated) || (best->integrated == g.integrated && g.vramGB > best->vramGB)) best = &g;
    }
    const bool weakGpu = best && (best->integrated || best->vramGB < 3);
    p.fastGpu = builtIn && separate;
    p.strong = best && !best->integrated && best->vramGB >= 5.5 && pc.ramGB >= 15 && pc.threads >= 8;

    if (best) p.notes.push_back({ Finding::Info, L"Your PC: " + best->name + (best->integrated ? L" (built in)" : L"") + L", " +
                                  std::to_wstring((int)(pc.ramGB + 0.5)) + L" GB memory" + (p.strong ? L". It's strong enough already, so expect little change." : L".") });
    p.notes.push_back({ Finding::Good, L"Turned on: fewer effects, priority boost, best performance power mode, VSync off, 30 FPS when tabbed out." });
    if (p.fastGpu) p.notes.push_back({ Finding::Good, L"Minecraft will use the fast graphics card (" + best->name + L") from its next start." });

    // Resolution is what a weak graphics card feels most. Only sizes that keep the refresh rate.
    if (weakGpu && pc.h > 900) {
        const ScreenSize* pick = nullptr;
        for (const auto& s : sizes)
            if (s.h <= 900 && s.h >= 720 && s.hz + 1 >= pc.hz && (!pick || s.w * s.h > pick->w * pick->h)) pick = &s;
        if (pick) {
            p.ini["play_resolution"] = std::to_string(pick->w) + "x" + std::to_string(pick->h);
            p.notes.push_back({ Finding::Good, L"The screen goes to " + std::to_wstring(pick->w) + L" x " + std::to_wstring(pick->h) +
                                L" while you play, for this graphics card. Softer picture; change it under Resolution." });
        }
    }
    if (pc.ramGB > 0 && pc.ramGB < 11) p.notes.push_back({ Finding::Warn, L"Only " + std::to_wstring((int)(pc.ramGB + 0.5)) + L" GB memory: close your browser and Discord streams while you play." });
    if (pc.onBattery) p.notes.push_back({ Finding::Warn, L"Running on battery: plug the charger in, laptops slow down a lot without it." });
    return p;
}

std::string packSettings(const std::map<std::string, std::string>& m) {
    std::string s;
    for (const auto& [k, v] : m) s += k + "=" + v + ";";
    return s;
}

std::map<std::string, std::string> unpackSettings(const std::string& s) {
    std::map<std::string, std::string> m;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, ';')) {
        size_t eq = item.find('=');
        if (eq != std::string::npos && eq > 0) m[item.substr(0, eq)] = item.substr(eq + 1);
    }
    return m;
}

std::map<std::string, std::string> settingsToRestore(const std::map<std::string, std::string>& before, const std::map<std::string, std::string>& set,
                                                      const std::map<std::string, std::string>& now) {
    std::map<std::string, std::string> out;
    for (const auto& [k, v] : before) {
        auto s = set.find(k), n = now.find(k);
        if (s != set.end() && n != now.end() && n->second == s->second && v != s->second) out[k] = v;
    }
    return out;
}

// ---------------- graphics card choice ----------------

std::wstring withGpuPreference(const std::wstring& value, const std::string& choice, std::string* before) {
    std::wstring out;
    if (before) before->clear();
    std::wstringstream ss(value);
    std::wstring item;
    while (std::getline(ss, item, L';')) {
        if (item.empty()) continue;
        if (_wcsnicmp(item.c_str(), L"GpuPreference=", 14) == 0) {
            if (before) for (wchar_t c : item.substr(14)) *before += (char)c;
            continue;
        }
        out += item + L";";
    }
    if (!choice.empty()) out += L"GpuPreference=" + std::wstring(choice.begin(), choice.end()) + L";";
    return out;
}

std::string setGameGpuPreference(const std::string& choice, const wchar_t* key) {
    static const wchar_t* GAME = L"Microsoft.MinecraftUWP_8wekyb3d8bbwe!Game";
    std::string before;
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, nullptr, 0, KEY_READ | KEY_SET_VALUE, nullptr, &k, nullptr) != ERROR_SUCCESS) return before;
    wchar_t buf[512] = L"";
    DWORD size = sizeof(buf) - sizeof(wchar_t);
    if (RegQueryValueExW(k, GAME, nullptr, nullptr, (BYTE*)buf, &size) != ERROR_SUCCESS) buf[0] = 0;
    std::wstring v = withGpuPreference(buf, choice, &before);
    if (v.empty()) RegDeleteValueW(k, GAME);
    else RegSetValueExW(k, GAME, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
    return before;
}
