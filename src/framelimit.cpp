#include "framelimit.h"
#include <windows.h>
#include "config.h"
#include "display.h"

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

namespace {

HANDLE timer() {
    static HANDLE t = [] {
        HANDLE h = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        return h ? h : CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);   // before Windows 10 1803
    }();
    return t;
}

void sleepFor(double seconds) {
    LARGE_INTEGER due;
    due.QuadPart = -(LONGLONG)(seconds * 1e7);
    if (due.QuadPart >= 0) return;
    if (timer() && SetWaitableTimer(timer(), &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer(), 200);
    else Sleep((DWORD)(seconds * 1000));
}

} // namespace

void frameLimit() {
    static LONGLONG next = 0;               // when the last frame was due
    static const double freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return (double)f.QuadPart; }();
    const bool background = g_cfg.bgLimit && gameTabbedOut();
    const double fps = background ? 30.0 : capRate(g_cfg.fpsCap, screenRefresh());
    if (fps <= 0) { next = 0; return; }

    const LONGLONG step = (LONGLONG)(freq / fps);
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    LONGLONG due = next + step;
    if (now.QuadPart > due + step) due = now.QuadPart;           // fell well behind: start over, no burst
    if (due > now.QuadPart + step) due = now.QuadPart + step;    // the cap was just raised
    // sleep most of the way, then spin the last half millisecond for an even rhythm
    double left = (due - now.QuadPart) / freq;
    const double spin = background ? 0 : 0.0005;
    if (left > spin) sleepFor(left - spin);
    if (!background)
        for (;;) { QueryPerformanceCounter(&now); if (now.QuadPart >= due) break; YieldProcessor(); }
    next = due;
}
