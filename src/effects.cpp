#include "effects.h"
#include <windows.h>
#include "config.h"
#include "frametimer_zones.h"
#include "log.h"
#include "zonehooks.h"

static BatchAllowance g_particles(16);

static DWORD WINAPI thread(LPVOID) {
    while (!g_cfg.lightEffects) Sleep(500);
    // The allowance starts again where the game itself ends a frame. Present would be wrong: it runs on
    // the render thread, so the reset would land in the middle of the next frame and make particles flicker.
    zones::g_after[ZONE_FRAME_END] = [] { g_particles.newFrame(); };
    auto ok = hookZones({ ZONE_FRAME_END, ZONE_PARTICLES, ZONE_WEATHER });
    if (ok[0] && ok[1]) zones::g_skip[ZONE_PARTICLES] = [] { return g_cfg.lightEffects && !g_particles.take(); };
    if (ok[2]) zones::g_skip[ZONE_WEATHER] = [] { return g_cfg.lightEffects; };
    logf("effects: particle limit %s, no rain or snow %s", ok[0] && ok[1] ? "ready" : "NOT available", ok[2] ? "ready" : "NOT available");
    return 0;
}

void startEffects() {
    if (HANDLE t = CreateThread(nullptr, 0, thread, nullptr, 0, nullptr)) CloseHandle(t);
}
