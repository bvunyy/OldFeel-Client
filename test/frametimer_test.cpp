// Checks the frame timer without the game. usage: frametimer_test [Minecraft.Windows.exe]
#include <windows.h>
#include <MinHook.h>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <thread>
#include "../src/effects.h"
#include "../src/frametimer_report.h"
#include "../src/frametimer_zones.h"
#include "../src/profsig.h"

using namespace zones;
static int bad = 0;
static void ok(bool v, const char* what) { printf("%s  %s\n", v ? "ok  " : "FAIL", what); bad += !v; }
static void burn(double ms) { int64_t e = ticks() + (int64_t)(ms / msPerTick()); while (ticks() < e) YieldProcessor(); }
static double self(int z) { return g_totals.self[z] * msPerTick(); }
static double total(int z) { return g_totals.total[z] * msPerTick(); }
static bool close(double a, double b) { return a > b * 0.98 && a < b * 1.25 + 0.5; }   // a busy PC only makes it longer

// stand-ins for the game's functions: every argument shape on the list
struct Obj { int v = 7; };
__declspec(noinline) void f1(Obj* o) { burn(1); o->v++; }
__declspec(noinline) void f3(Obj* o, const int& a, const bool b) { burn(1); o->v = a + b; }
__declspec(noinline) void f4(Obj* o, int& a, const int& b, Obj& c) { a = b + c.v + o->v; burn(1); }
__declspec(noinline) uint64_t f5(Obj* o, int& a, int& b, int& c, std::string&& s) { return o->v + a + b + c + s.size(); }
__declspec(noinline) void fThrow(Obj*) { burn(1); throw std::runtime_error("x"); }
// stand-ins for Fewer effects: a particle batch handed in, rain, and the end of a frame
static std::atomic<int> g_drawn{ 0 }, g_rain{ 0 }, g_frames{ 0 };
static bool g_light = false;
static BatchAllowance g_allow(16);
__declspec(noinline) void fBatch(Obj*, const int& d) { g_drawn += d; }
__declspec(noinline) void fRain(Obj*, const int& d) { g_rain += d; }
__declspec(noinline) void fEnd(Obj*, int&&) { g_frames++; }
template <int N> static void hookCount(void* f) { if (MH_CreateHook(f, (void*)&counted<N>, (void**)&g_orig[N]) != MH_OK || MH_EnableHook(f) != MH_OK) ok(false, "hook"); }
template <int N> static void hook(void* f) { if (MH_CreateHook(f, (void*)&timed<N>, (void**)&g_orig[N]) != MH_OK || MH_EnableHook(f) != MH_OK) ok(false, "hook"); }

int wmain(int argc, wchar_t** argv) {
    g_on = true; g_t0 = ticks(); g_loopZone = 0;
    // nesting: 2 ms own + 3 ms child + 1 ms grandchild
    for (int i = 0; i < 10; i++) { Scope a(1); burn(2); { Scope b(2); burn(3); { Scope c(3); burn(1); } } }
    ok(close(total(1), 60) && close(self(1), 20) && close(self(2), 30) && close(self(3), 10), "own time leaves out the parts inside");
    ok(g_totals.under[2][1] == g_totals.total[2] && g_totals.under[1][NONE] == g_totals.total[1], "who called whom");
    { Scope a(4); burn(2); { Scope b(4); burn(2); } }
    ok(close(total(4), 4) && close(self(4), 4) && g_totals.calls[4] == 2, "a function inside itself isn't counted twice");

    // hooks pass arguments and results through
    ok(MH_Initialize() == MH_OK, "MinHook starts");
    hook<10>((void*)&f1); hook<11>((void*)&f3); hook<12>((void*)&f4); hook<13>((void*)&f5); hook<14>((void*)&fThrow);
    Obj o, c; int a = 0, b = 5, d = 6;
    f1(&o); ok(o.v == 8, "hook: one argument");
    f3(&o, 40, true); ok(o.v == 41, "hook: reference and bool");
    f4(&o, a, b, c); ok(a == 53, "hook: four arguments");
    ok(f5(&o, a, b, d, std::string("abc")) == 41 + 53 + 5 + 6 + 3, "hook: five arguments and a result");
    bool caught = false; try { fThrow(&o); } catch (const std::runtime_error&) { caught = true; }
    ok(caught && t_th.depth == 0 && g_totals.calls[14] == 1, "hook: an exception passes through cleanly");
    g_on = false; f1(&o); ok(g_totals.calls[10] == 1 && o.v == 42, "switched off: function runs, nothing recorded"); g_on = true;

    // Fewer effects on the same hooks
    hookCount<ZONE_PARTICLES>((void*)&fBatch); hookCount<ZONE_WEATHER>((void*)&fRain); hook<ZONE_FRAME_END>((void*)&fEnd);
    g_after[ZONE_FRAME_END] = [] { g_allow.newFrame(); };
    g_skip[ZONE_PARTICLES] = [] { return g_light && !g_allow.take(); };
    g_skip[ZONE_WEATHER] = [] { return g_light; };
    auto frame = [&](int batches) { int was = g_drawn; for (int i = 0; i < batches; i++) fBatch(&o, 1); fRain(&o, 1); fEnd(&o, 1); return g_drawn - was; };
    ok(frame(100) == 100 && g_rain == 1 && g_frames == 1, "effects off: everything is drawn");
    g_light = true;
    ok(frame(100) == 16 && g_rain == 1 && g_frames == 2, "effects on: 16 batches, no rain, frame still ends");
    ok(frame(5) == 5 && frame(16) == 16 && frame(17) == 16, "effects on: every frame gets its own 16, quiet ones lose nothing");
    { int was = g_drawn; std::vector<std::thread> t; for (int k = 0; k < 4; k++) t.emplace_back([] { Obj x; for (int i = 0; i < 1000; i++) fBatch(&x, 1); });
      for (auto& x : t) x.join(); ok(g_drawn - was == 16, "effects on: exactly 16 from four threads at once"); fEnd(&o, 1); }
    g_on = false; ok(frame(100) == 16, "effects work without the frame timer"); g_on = true;
    g_light = false; ok(frame(100) == 100 && g_rain == 2, "switched off again: all back");

    // cost of one timed call
    int64_t t0 = ticks(); for (int i = 0; i < 200000; i++) { Scope s(20); } double ns = (ticks() - t0) * msPerTick() / 200000 * 1e6;
    printf("      one timed call costs %.0f ns\n", ns); ok(ns < 1000, "cheap enough");

    // stutters
    for (int i = 0; i < 200; i++) { Scope s(0); burn(1); }
    { Scope s(0); burn(1); Scope h(5); burn(25); }
    bool one = false; for (auto& s : g_spikes) one |= s.ms > 25 && s.self[5] > 24 && s.self[0] < 5;
    ok(one, "stutter found, with the part that caused it");

    // summary from made-up seconds: 60 smooth, 10 bad ones where mobs take longer
    ZoneInfo z[MAX]; for (auto& t : TIMED_ZONES) z[t.id] = { t.label, t.countOnly, t.wait, true }; z[13].found = false;
    static int64_t under[MAX][MAX + 1]{}; under[12][11] = 100;
    auto make = [](double fps, double gpu, double mobs, double wait) {
        std::vector<Second> v;
        for (int i = 0; i < 70; i++) {
            Second s; s.at = i; bool slow = i >= 60; s.frames = s.turns = slow ? fps / 2 : fps; s.gpu = gpu;
            s.self[12] = s.turns * mobs * (slow ? 4 : 1); s.calls[12] = s.turns * 20; s.self[0] = s.turns * 1; s.calls[0] = s.turns;
            s.self[16] = s.turns * wait; s.calls[16] = s.turns; s.total[0] = s.self[0] + s.self[12] + s.self[16]; v.push_back(s);
        }
        return v; };
    Limits free, cap; cap.cap = 120; Limits vs; vs.vsync = true; vs.refresh = 240;
    auto cpu = make(300, 50, 1, 0.1);
    std::string r = report(cpu, g_spikes, z, under, free, 0, "TEST\n");
    ok(r.find("overall:      The processor's main thread") != std::string::npos, "verdict: processor");
    ok(report(make(300, 98, 1, 1), {}, z, under, free, 0, "").find("The graphics card") != std::string::npos, "verdict: graphics card");
    ok(report(make(300, 60, 1, 3), {}, z, under, free, 0, "").find("The render thread") != std::string::npos, "verdict: render thread");
    ok(report(make(120, 60, 1, 3), {}, z, under, cap, 0, "").find("The FPS cap") != std::string::npos, "verdict: FPS cap");
    ok(report(make(240, 60, 1, 3), {}, z, under, vs, 0, "").find("240 Hz") != std::string::npos, "verdict: VSync");
    ok(r.find("NOT FOUND IN THIS GAME VERSION: Animated textures") != std::string::npos, "missing parts are named");
    ok(report({ cpu.begin(), cpu.begin() + 5 }, {}, z, under, free, 0, "").find("Play a bit longer") != std::string::npos, "too short a recording says so");
    printf("\n%s\n", r.c_str());

    if (argc > 1) {                                     // the real function list (the game isn't run)
        HMODULE m = LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
        std::vector<const char*> sigs; for (auto& t : TIMED_ZONES) sigs.push_back(t.signature);
        DWORD t = GetTickCount(); auto f = findZoneFunctions(m, sigs); printf("function list read in %lu ms\n", GetTickCount() - t);
        int n = 0;
        for (size_t i = 0; i < f.size(); i++) {
            const auto& t2 = TIMED_ZONES[i]; int fit = 0;
            for (auto& x : f[i]) if (t2.isVirtual ? x.inVtable : (f[i].size() == 1 && (!t2.maxSize || x.size <= t2.maxSize))) fit++;
            printf("  %-40s %zu match(es), %s", t2.label, f[i].size(), fit ? "usable" : "NOT usable");
            for (auto& x : f[i]) printf("  +0x%llx (%u bytes%s)", (unsigned long long)(x.start - (uint8_t*)m), x.size, x.inVtable ? ", virtual" : "");
            puts(""); n += fit == 1;
        }
        ok(n == (int)f.size(), "every part found exactly once in this game version");
    }
    printf(bad ? "%d FAILED\n" : "all passed\n", bad);
    return bad != 0;
}
