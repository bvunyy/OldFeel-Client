// Checks the decisions behind the FPS cap, the watcher and the PC check. No game, no settings changed.
// usage: pcperf_test <empty scratch folder>
#include <windows.h>
#include <cstdio>
#include <fstream>
#include "../client/lowend.h"
#include "../client/pccheck.h"
#include "../client/winperf.h"
#include "../src/framelimit.h"
#include "../src/pcwatch_logic.h"

static int bad = 0;
static void ok(bool v, const char* what) { printf("%s  %s\n", v ? "ok  " : "FAIL", what); bad += !v; }

static void png(const fs::path& p, int w, int h) {             // only the header is ever read
    fs::create_directories(p.parent_path());
    unsigned char b[33] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R' };
    for (int i = 0; i < 4; i++) { b[16 + i] = (unsigned char)(w >> (24 - 8 * i)); b[20 + i] = (unsigned char)(h >> (24 - 8 * i)); }
    std::ofstream(p, std::ios::binary).write((char*)b, sizeof(b));
}
static void write(const fs::path& p, const std::string& s) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << s; }
static void pack(const fs::path& dir, const char* id, const char* name) {
    write(dir / L"manifest.json", std::string("{\"header\":{\"name\":\"") + name + "\",\"uuid\":\"" + id + "\",\"version\":[1,0,0]}}");
}
static int polling(int hz, double seconds) { PollingMeter m; for (int i = 0; i < hz * seconds; i++) m.event(double(i) / hz); return m.rate(); }

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 2;
    // FPS cap
    ok(capRate(0, 240) == 0 && capRate(-1, 240) == 237 && capRate(-1, 60) == 57 && capRate(-2, 144) == 144, "cap: off, just under, same as screen");
    ok(capRate(-1, 0) == 0 && capRate(120, 0) == 120 && capRate(5, 240) == 0, "cap: unknown screen, fixed number, silly number");

    // tabbed out (ten feeds a second)
    auto feed = [](FrontTracker& f, bool front, int ticks) { bool out = false; for (int i = 0; i < ticks; i++) { f.feed(front); out |= f.tabbedOut; } return out; };
    { FrontTracker f; ok(!feed(f, false, 600) && !f.inFront, "tabbed out: never while the game starts behind another window");
      ok(!feed(f, true, 5) && !feed(f, false, 300), "tabbed out: a short flash to the front during start doesn't count");
      ok(!feed(f, true, 30) && !feed(f, false, 9) && feed(f, false, 1), "tabbed out: one second after leaving a game in use");
      f.feed(true); ok(!f.tabbedOut && f.inFront, "tabbed out: over as soon as it's back in front"); }

    // Low-end mode on made-up PCs
    std::vector<ScreenSize> sizes{ { 1600, 900, 60 }, { 1366, 768, 60 }, { 1280, 720, 60 } };
    auto has = [](const LowEndPlan& p, const wchar_t* s) { for (auto& n : p.notes) if (n.text.find(s) != std::wstring::npos) return true; return false; };
    { PcInfo pc{ { { L"Intel UHD Graphics", 0.1, true } }, 8, 8, 1920, 1080, 60, true };
      auto p = planLowEnd(pc, sizes);
      ok(p.ini["play_resolution"] == "1600x900" && p.ini["light_effects"] == "1" && !p.fastGpu && !p.strong, "low-end: built-in graphics get 1600x900 and fewer effects");
      ok(has(p, L"8 GB memory: close") && has(p, L"battery"), "low-end: little memory and battery are pointed out");
      for (auto& s : sizes) s.hz = 30;
      ok(!planLowEnd(pc, sizes).ini.count("play_resolution"), "low-end: never a resolution with a lower refresh rate");
      for (auto& s : sizes) s.hz = 60;
      pc.h = 768; pc.w = 1366; ok(!planLowEnd(pc, sizes).ini.count("play_resolution"), "low-end: small screens are left alone"); }
    { PcInfo pc{ { { L"AMD Radeon(TM) Graphics", 0.5, true }, { L"NVIDIA GeForce RTX 3050 Laptop GPU", 4, false } }, 16, 12, 1920, 1080, 60, false };
      auto p = planLowEnd(pc, sizes);
      ok(p.fastGpu && has(p, L"fast graphics card (NVIDIA") && !p.ini.count("play_resolution"), "low-end: laptop with two cards uses the fast one"); }
    { PcInfo pc{ { { L"NVIDIA GeForce RTX 3060 Ti", 8, false } }, 32, 20, 1920, 1080, 240, false };
      auto p = planLowEnd(pc, sizes); ok(p.strong && !p.fastGpu && !p.ini.count("play_resolution"), "low-end: a strong PC is told so"); }
    ok(!planLowEnd({}, {}).ini.count("play_resolution"), "low-end: an unreadable PC still gets the safe settings");
    { std::map<std::string, std::string> before{ { "a", "0" }, { "b", "0" }, { "c", "1" }, { "gpu", "" } }, set{ { "a", "1" }, { "b", "1" }, { "c", "1" }, { "gpu", "2" } };
      ok(unpackSettings(packSettings(before)) == before, "low-end: remembered settings read back the same");
      auto r = settingsToRestore(before, set, { { "a", "1" }, { "b", "0" }, { "c", "1" } });
      ok(r.size() == 1 && r["a"] == "0", "low-end: switching off keeps what was changed by hand"); }
    { std::string was;
      ok(withGpuPreference(L"AutoHDREnable=2097;", "2", &was) == L"AutoHDREnable=2097;GpuPreference=2;" && was.empty(), "graphics card choice: other settings are kept");
      ok(withGpuPreference(L"GpuPreference=1;AutoHDREnable=2097;", "", &was) == L"AutoHDREnable=2097;" && was == "1", "graphics card choice: removed cleanly");
      const wchar_t* key = L"Software\\OldFeelTest\\Gpu";
      ok(setGameGpuPreference("2", key).empty() && setGameGpuPreference("", key) == "2" && setGameGpuPreference("", key).empty(), "graphics card choice: written, read and removed (test key)");
      RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\OldFeelTest\\Gpu"); }
    { PcInfo pc = readPc(); printf("      this PC: %.0f GB, %d threads, %dx%d @ %d%s\n", pc.ramGB, pc.threads, pc.w, pc.h, pc.hz, pc.onBattery ? ", battery" : "");
      for (auto& x : pc.gpus) printf("      graphics: %ls, %.1f GB%s\n", x.name.c_str(), x.vramGB, x.integrated ? ", built in" : "");
      ok(!pc.gpus.empty() && pc.ramGB > 1 && pc.threads > 0, "reads this PC"); }

    // downloads
    { DownloadDetector d; bool f1 = d.feed(5e6, 1e5, 5), f2 = d.feed(5e6, 1e5, 5), f3 = d.feed(5e6, 1e5, 5);
      ok(!f1 && !f2 && f3, "download: warns after 15 s");
      bool again = false; for (int i = 0; i < 119; i++) again |= d.feed(5e6, 1e5, 5);
      ok(!again && d.feed(5e6, 1e5, 5), "download: quiet for ten minutes, then again"); }
    { DownloadDetector d; bool f = false; for (int i = 0; i < 20; i++) f |= d.feed(5e6, 4.6e6, 5); ok(!f, "download: the game's own server packs don't count"); }
    { DownloadDetector d; bool f = false; for (int i = 0; i < 20; i++) f |= d.feed(4e5, 5e4, 5); ok(!f, "download: normal traffic is ignored");
      f = false; for (int i = 0; i < 20; i++) f |= d.feed(i % 3 ? 5e6 : 1e4, 0, 5); ok(!f, "download: short bursts are ignored"); }

    // CPU slowing down
    auto run = [](double early, double late, double load, int minutes, int* pct = nullptr) {
        SlowdownDetector s; int hits = 0;
        for (int t = 0; t < minutes * 60; t += 5) hits += s.feed(t < 420 ? early : late, t < 420 ? 40 : load, 5);
        if (pct) *pct = s.percentSlower();
        return hits; };
    int pct = 0;
    ok(run(130, 95, 40, 20, &pct) > 0 && pct == 27, "heat: 27% slower under the same load is caught");
    ok(run(130, 125, 40, 20) == 0, "heat: small drift is fine");
    ok(run(130, 80, 5, 20) == 0, "heat: slower because it's idle is fine");
    ok(run(130, 95, 40, 9) == 0, "heat: nothing before ten minutes");

    // mouse
    ok(polling(125, 2) == 125 && polling(1000, 2) == 1000 && polling(4000, 2) == 4000 && polling(8000, 1) == 8000, "mouse: 125 / 1000 / 4000 / 8000 Hz");
    { PollingMeter m; for (int i = 0; i < 50; i++) m.event(i * 0.001); ok(m.rate() == 0, "mouse: too little movement gives no answer"); }
    ok(checkMouse(1000).level == Finding::Good && checkMouse(8000).level == Finding::Warn && checkMouse(125).level == Finding::Warn && checkMouse(0).level == Finding::Info, "mouse: verdicts");

    // texture packs, in a made-up Users folder
    fs::path users = fs::path(argv[1]) / L"Users", rp = users / L"Shared" / L"games" / L"com.mojang" / L"resource_packs";
    SetEnvironmentVariableW(L"OLDFEEL_USERS_DIR", users.c_str());
    Profile prof{ L"1", users / L"1" / L"games" / L"com.mojang" / L"minecraftpe", {} };
    pack(rp / L"heavy", "aaaaaaaa-0000-0000-0000-000000000001", "Heavy");
    pack(rp / L"light", "aaaaaaaa-0000-0000-0000-000000000002", "Light");
    pack(rp / L"subs", "aaaaaaaa-0000-0000-0000-000000000003", "Subs");
    pack(rp / L"unused", "aaaaaaaa-0000-0000-0000-000000000004", "Unused");
    for (int i = 0; i < 9; i++) {
        std::wstring n = L"b" + std::to_wstring(i) + L".png";
        png(rp / L"heavy/textures/blocks" / n, i ? 256 : 16, 256);
        png(rp / L"light/textures/blocks/deep" / n, i ? 16 : 512, 16);
        png(rp / L"subs/textures/blocks" / n, 16, 16);
        png(rp / L"subs/subpacks/hd/textures/blocks" / n, 128, 128);
        png(rp / L"unused/textures/blocks" / n, 512, 512);
    }
    png(rp / L"light/textures/environment/overworld_cubemap/cubemap_0.png", 4096, 4096);
    write(prof.pe / L"global_resource_packs.json",
          "[{\"pack_id\":\"aaaaaaaa-0000-0000-0000-000000000001\",\"version\":[1,0,0]},"
          "{\"pack_id\":\"aaaaaaaa-0000-0000-0000-000000000002\",\"version\":[1,0,0]},"
          "{\"pack_id\":\"aaaaaaaa-0000-0000-0000-000000000003\",\"subpack\":\"hd\",\"version\":[1,0,0]}]");
    auto f = checkPacks(prof);
    std::wstring all; for (const auto& x : f) all += x.text + L"\n";
    ok(all.find(L"Heavy: 256x") != std::wstring::npos, "packs: 256x pack found");
    ok(all.find(L"Subs: 128x") != std::wstring::npos, "packs: the chosen sub-pack counts");
    ok(all.find(L"Light: very large sky images (4096") != std::wstring::npos && all.find(L"Light: 512x") == std::wstring::npos, "packs: big sky found, one odd block ignored");
    ok(all.find(L"Unused") == std::wstring::npos && f.size() == 3, "packs: packs that are off are skipped");

    ok(checkOverlays(0, L"C:\\x")[0].level == Finding::Info, "overlays: game not running");
    auto own = checkOverlays(GetCurrentProcessId(), L"C:\\x");
    for (const auto& x : own) printf("      %ls\n", x.text.c_str());          // a real overlay may be in here: graphics were used above
    ok(own[0].level != Finding::Info, "overlays: reads a running program's modules");

    for (const auto& s : smallerScreenSizes()) printf("      offered size %d x %d, up to %d Hz\n", s.w, s.h, s.hz);
    printf(bad ? "%d FAILED\n" : "all passed\n", bad);
    return bad != 0;
}
