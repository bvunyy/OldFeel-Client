#pragma once
#include <map>
#include <string>
#include <vector>
#include "pccheck.h"
#include "winperf.h"

// Low-end mode: looks at the PC and picks OldFeel's settings for it. The choosing (planLowEnd) knows
// nothing about Windows, so test/pcperf_test.cpp can feed it made-up PCs.

struct Gpu { std::wstring name; double vramGB = 0; bool integrated = false; };
struct PcInfo {
    std::vector<Gpu> gpus;           // real ones, without software renderers
    double ramGB = 0;
    int threads = 0;
    int w = 0, h = 0, hz = 0;        // main screen
    bool onBattery = false;
};
PcInfo readPc();

struct LowEndPlan {
    std::map<std::string, std::string> ini;     // config.ini keys and values to set
    bool fastGpu = false;                       // tell Windows to use the separate graphics card
    bool strong = false;                        // little to gain here
    std::vector<Finding> notes;                 // what was picked and why, and what only the player can do
};
LowEndPlan planLowEnd(const PcInfo& pc, const std::vector<ScreenSize>& sizes);

// "key=value;key=value" of what the settings were, and what to put back: only keys that still have
// the value Low-end mode gave them, so anything changed by hand since then stays.
std::string packSettings(const std::map<std::string, std::string>& m);
std::map<std::string, std::string> unpackSettings(const std::string& s);
std::map<std::string, std::string> settingsToRestore(const std::map<std::string, std::string>& before, const std::map<std::string, std::string>& set,
                                                      const std::map<std::string, std::string>& now);

// Windows' Settings > Display > Graphics choice for Minecraft (2 = fast graphics card). Other settings
// in the same registry value (Auto HDR...) are kept. Returns the choice before, "" = none.
std::string setGameGpuPreference(const std::string& choice, const wchar_t* key = L"Software\\Microsoft\\DirectX\\UserGpuPreferences");
std::wstring withGpuPreference(const std::wstring& value, const std::string& choice, std::string* before);
