#pragma once
// The frame timer's bookkeeping, free of the game so test/frametimer_test.cpp can check it.
// Every timed function is a zone. Each thread keeps a stack of open zones, so a zone's own time is
// its total minus the zones inside it, and the report can show who called whom.
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>

namespace zones {

constexpr int MAX = 40, NONE = MAX;

inline int64_t ticks() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
inline double msPerTick() { static const double k = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1000.0 / f.QuadPart; }(); return k; }

struct Totals {                                    // since the start, all threads
    std::atomic<int64_t> total[MAX]{}, self[MAX]{}, calls[MAX]{};
    std::atomic<int64_t> under[MAX][MAX + 1]{};    // time spent in [zone] when called from [parent], NONE = on its own
    std::atomic<DWORD> thread[MAX]{};
};
inline Totals g_totals;

// A main-loop turn that took far longer than usual, with what it spent its time on.
struct Spike { double atSec, ms; float self[MAX]; };
inline std::mutex g_spikeMu;
inline std::vector<Spike> g_spikes;                // the longest ones, at most 200

inline std::atomic<bool> g_on{ false };
inline int g_loopZone = -1;                        // the zone that is one turn of the main loop
inline std::atomic<int64_t> g_t0{ 0 };

struct Frame { int zone; int64_t start, inside; };
struct Thread {
    Frame stack[64];
    int depth = 0;
    int64_t turn[MAX]{};                           // self time per zone within the current main-loop turn
    double usual = 0;                              // running usual length of a turn, ms
    int turns = 0;
};
inline thread_local Thread t_th;

inline void count(int zone) { if (g_on.load(std::memory_order_relaxed)) g_totals.calls[zone].fetch_add(1, std::memory_order_relaxed); }

inline void endTurn(Thread& t, int64_t now, int64_t took) {
    double ms = took * msPerTick();
    if (++t.turns > 120 && ms > 8 && ms > t.usual * 2.5) {
        Spike s{ (now - g_t0.load()) * msPerTick() / 1000, ms, {} };
        for (int i = 0; i < MAX; i++) s.self[i] = (float)(t.turn[i] * msPerTick());
        std::lock_guard<std::mutex> l(g_spikeMu);
        if (g_spikes.size() < 200) g_spikes.push_back(s);
        else {
            auto low = std::min_element(g_spikes.begin(), g_spikes.end(), [](const Spike& a, const Spike& b) { return a.ms < b.ms; });
            if (low->ms < ms) *low = s;
        }
    }
    double step = t.usual == 0 ? 1 : 0.02;         // spikes barely move the usual length
    t.usual += (std::min(ms, t.usual > 0 ? t.usual * 2 : ms) - t.usual) * step;
    memset(t.turn, 0, sizeof(t.turn));
}

// Opens a zone for as long as the object lives; also closes it when an exception passes through.
class Scope {
public:
    explicit Scope(int zone) {
        Thread& t = t_th;
        if (!g_on.load(std::memory_order_relaxed) || t.depth >= 64) return;
        open_ = true;
        t.stack[t.depth++] = { zone, ticks(), 0 };
    }
    ~Scope() {
        if (!open_) return;
        Thread& t = t_th;
        const Frame f = t.stack[--t.depth];
        const int64_t now = ticks(), took = now - f.start, own = took - f.inside;
        const int parent = t.depth ? t.stack[t.depth - 1].zone : NONE;
        if (t.depth) t.stack[t.depth - 1].inside += took;
        bool again = false;                        // already open further up: its total has this time
        for (int i = 0; i < t.depth; i++) again |= t.stack[i].zone == f.zone;
        const auto rl = std::memory_order_relaxed;
        if (!again) {
            g_totals.total[f.zone].fetch_add(took, rl);
            g_totals.under[f.zone][parent].fetch_add(took, rl);
        }
        g_totals.self[f.zone].fetch_add(own, rl);
        g_totals.calls[f.zone].fetch_add(1, rl);
        g_totals.thread[f.zone].store(GetCurrentThreadId(), rl);
        t.turn[f.zone] += own;
        if (f.zone == g_loopZone && !again) endTurn(t, now, took);
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
private:
    bool open_ = false;
};

// The detour for zone N. Every timed function takes at most 8 whole-number or pointer arguments and
// returns one or nothing, so passing 8 registers/stack slots through fits them all.
using Fn8 = uint64_t(__fastcall*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
inline Fn8 g_orig[MAX]{};
// Other features on the same hooks: g_skip = true leaves this call out (only for counted functions that
// return nothing), g_after runs once the call is done.
inline std::atomic<bool (*)()> g_skip[MAX]{};
inline std::atomic<void (*)()> g_after[MAX]{};
struct After { int zone; ~After() { if (auto f = g_after[zone].load(std::memory_order_relaxed)) f(); } };
template <int N> uint64_t __fastcall timed(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g, uint64_t h) {
    After after{ N };
    Scope s(N);
    return g_orig[N](a, b, c, d, e, f, g, h);
}
template <int N> uint64_t __fastcall counted(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g, uint64_t h) {
    if (auto skip = g_skip[N].load(std::memory_order_relaxed)) if (skip()) return 0;
    count(N);
    return g_orig[N](a, b, c, d, e, f, g, h);
}

} // namespace zones
