#include <windows.h>
#include <MinHook.h>
#include "config.h"
#include "hooks/hooks.h"
#include "log.h"
#include "overlay.h"
#include "perf.h"
#include "display.h"
#include "pcwatch.h"
#include "frametimer.h"
#include "effects.h"
#include "netwatch.h"

static HMODULE g_self = nullptr;

static DWORD WINAPI init(LPVOID) {
    logInit(g_self);
    logf("OldFeel loaded");
    loadConfig(g_self);
    perfInit(g_self);

    if (MH_Initialize() != MH_OK) { logf("MH_Initialize failed"); return 0; }

    // Shader swap first and on its own: the game loads its materials early, so every millisecond counts.
    int fileHooks = installShaderSwap(g_self);
    MH_EnableHook(MH_ALL_HOOKS);
    logf("%d of 2 file hooks active", fileHooks);

    // Next most urgent: the game makes its swap chain soon after start, and tearing can only be
    // allowed at that moment.
    displayInit(g_self);
    startOverlay();
    startPcWatch(g_self);
    startFrameTimer(g_self);
    startEffects();
    startNetWatch(g_self);
    installVsync();
    MH_EnableHook(MH_ALL_HOOKS);

    // Always install: with hurtcam=0 the hooks just pass through, so config.ini can switch the
    // hurtcam on and off live.
    // Entity culling is unfinished (measuring only): its hook is made only when asked for.
    if (g_cfg.cullEntities) {
        int culled = installCull();
        MH_EnableHook(MH_ALL_HOOKS);
        logf("%d of 1 cull hook active (measuring only)", culled);
    }

    int hooked = installHurtCam();
    MH_EnableHook(MH_ALL_HOOKS);
    logf("%d of 2 hurtcam hooks active (hurtcam=%d)", hooked, g_cfg.hurtcam);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID) {
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        g_self = h;
        DisableThreadLibraryCalls(h);
        if (HANDLE t = CreateThread(nullptr, 0, init, nullptr, 0, nullptr)) CloseHandle(t);
        break;
    case DLL_PROCESS_DETACH:
        MH_DisableHook(MH_ALL_HOOKS);
        MH_Uninitialize();
        break;
    }
    return TRUE;
}
