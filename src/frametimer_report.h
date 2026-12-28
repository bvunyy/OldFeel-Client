#pragma once
// Turns the frame timer's per-second samples into the summary text. No Windows, no game: see test/.
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>
#include "zonestats.h"

namespace zones {

struct Second {                          // one second of play
    double at = 0, len = 1;              // seconds since the start, length
    double frames = 0, turns = 0;        // pictures shown, main-loop turns
    double gpu = -1;                     // graphics card's 3D load for the game, percent; -1 unknown
    double total[MAX]{}, self[MAX]{}, calls[MAX]{};   // ms, ms, count within this second
    double fps() const { return frames / len; }
};

struct ZoneInfo { const char* name = nullptr; bool countOnly = false; bool wait = false; bool found = false; };

struct Means {
    double fps = 0, typical = 0;                  // mean and median: a few slow seconds move only the mean
    double gpu = -1, self[MAX]{}, total[MAX]{}, calls[MAX]{};   // zones: per main-loop turn
};

inline Means mean(const std::vector<const Second*>& v) {
    Means m;
    double frames = 0, len = 0, turns = 0, gpu = 0; int gpuN = 0;
    for (auto* s : v) {
        frames += s->frames; len += s->len; turns += s->turns;
        if (s->gpu >= 0) { gpu += s->gpu; gpuN++; }
        for (int i = 0; i < MAX; i++) { m.self[i] += s->self[i]; m.total[i] += s->total[i]; m.calls[i] += s->calls[i]; }
    }
    if (len > 0) m.fps = frames / len;
    std::vector<double> f;
    for (auto* s : v) f.push_back(s->fps());
    std::sort(f.begin(), f.end());
    if (!f.empty()) m.typical = f[f.size() / 2];
    if (gpuN) m.gpu = gpu / gpuN;
    double per = turns > 0 ? turns : frames > 0 ? frames : 1;
    for (int i = 0; i < MAX; i++) { m.self[i] /= per; m.total[i] /= per; m.calls[i] /= per; }
    return m;
}

struct Limits { double cap = 0; bool vsync = false; int refresh = 0; };   // what may hold the FPS on purpose

// What holds the frame rate back. waitCpu = main loop's time spent waiting for the render thread.
inline std::string verdict(const Means& m, const ZoneInfo* z, const Limits& l, int loop) {
    if (l.cap > 0 && m.typical > l.cap * 0.95) return "The FPS cap: the game is held at " + std::to_string((int)(l.cap + 0.5)) + ". Record again without it.";
    if (l.vsync && l.refresh && m.typical > l.refresh * 0.95 && m.typical < l.refresh * 1.05) return "VSync or the screen's refresh rate (" + std::to_string(l.refresh) + " Hz). Record again with VSync off.";
    if (m.gpu >= 93) return "The graphics card: it's busy all the time. Lighter shaders, sky and resolution would help; less CPU work wouldn't.";
    if (loop < 0 || m.total[loop] <= 0) return "Unknown: the game's main loop wasn't found.";
    double wait = 0;
    for (int i = 0; i < MAX; i++) if (z[i].wait) wait += m.self[i];
    double share = wait / m.total[loop];
    if (share > 0.25) return "The render thread: the main loop waits for it " + std::to_string((int)(share * 100 + 0.5)) + "% of the time. Fewer separate things to draw would help.";
    return "The processor's main thread. See which part takes the most time below.";
}

inline std::string report(const std::vector<Second>& all, const std::vector<Spike>& spikes, const ZoneInfo* z,
                          const int64_t (*under)[MAX + 1], const Limits& l, int loop, const std::string& head) {
    std::string o = head;
    char b[512];
    auto add = [&](const char* f, auto... a) { snprintf(b, sizeof(b), f, a...); o += b; };
    if (all.size() < 10) { add("Only %d seconds of play so far. Play a bit longer.\n", (int)all.size()); return o; }
    std::vector<const Second*> v;
    for (auto& s : all) v.push_back(&s);
    std::sort(v.begin(), v.end(), [](auto* a, auto* b) { return a->fps() < b->fps(); });
    size_t n = std::max<size_t>(v.size() / 10, 3);
    Means every = mean(v), slow = mean({ v.begin(), v.begin() + n }), fast = mean({ v.end() - n, v.end() });

    add("Seconds of play measured: %d\n\n", (int)all.size());
    add("WHAT HOLDS IT BACK\n  overall:      %s\n", verdict(every, z, l, loop).c_str());
    add("  slowest 10%%:  %s\n\n", verdict(slow, z, l, loop).c_str());
    add("                                              all    slowest 10%%  fastest 10%%\n");
    add("  FPS                                    %8.0f      %8.0f     %8.0f\n", every.fps, slow.fps, fast.fps);
    if (every.gpu >= 0) add("  Graphics card load (%%)                 %8.0f      %8.0f     %8.0f\n", every.gpu, slow.gpu, fast.gpu);

    o += "\nTIME PER FRAME, ms (own time: without the parts listed separately)\n";
    std::vector<int> order;
    for (int i = 0; i < MAX; i++) if (z[i].name && !z[i].countOnly && every.calls[i] > 0) order.push_back(i);
    std::sort(order.begin(), order.end(), [&](int a, int b) { return every.self[a] > every.self[b]; });
    for (int i : order) add("  %-38s %8.3f      %8.3f     %8.3f\n", z[i].name, every.self[i], slow.self[i], fast.self[i]);

    o += "\nHOW MANY PER FRAME\n";
    for (int i = 0; i < MAX; i++)
        if (z[i].name && every.calls[i] > 0) add("  %-38s %8.1f      %8.1f     %8.1f\n", z[i].name, every.calls[i], slow.calls[i], fast.calls[i]);

    o += "\nWHO CALLS WHAT (total ms, share of the caller)\n";
    for (int i : order) {
        int64_t sum = 0;
        for (int p = 0; p <= MAX; p++) sum += under[i][p];
        for (int p = 0; p <= MAX; p++) if (sum && under[i][p] * 20 > sum)
            add("  %-38s in %-38s %3.0f%%\n", z[i].name, p == NONE ? "(own thread or not timed)" : z[p].name ? z[p].name : "?", 100.0 * under[i][p] / sum);
    }

    add("\nSTUTTERS: %d frames took over 2.5x the usual time\n", (int)spikes.size());
    std::vector<Spike> s = spikes;
    std::sort(s.begin(), s.end(), [](const Spike& a, const Spike& b) { return a.ms > b.ms; });
    for (size_t k = 0; k < s.size() && k < 15; k++) {
        std::vector<int> top;
        for (int i = 0; i < MAX; i++) if (s[k].self[i] > 0) top.push_back(i);
        std::sort(top.begin(), top.end(), [&](int a, int c) { return s[k].self[a] > s[k].self[c]; });
        add("  at %4d:%02d  %6.1f ms:", (int)s[k].atSec / 60, (int)s[k].atSec % 60, s[k].ms);
        for (size_t t = 0; t < top.size() && t < 3; t++) add("%s %s %.1f", t ? "," : "", z[top[t]].name ? z[top[t]].name : "?", s[k].self[top[t]]);
        o += "\n";
    }
    o += "\nNOT FOUND IN THIS GAME VERSION:";
    bool any = false;
    for (int i = 0; i < MAX; i++) if (z[i].name && !z[i].found) { o += any ? ", " : " "; o += z[i].name; any = true; }
    o += any ? "\n" : " nothing, all parts were timed\n";
    return o;
}

} // namespace zones
