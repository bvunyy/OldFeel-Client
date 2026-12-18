// Maps the game exe (not run) and checks the profiler-signature finder the DLL uses.
// usage: profsig_test <Minecraft.Windows.exe> <expected offset hex, e.g. 5ef7440>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include "../src/profsig.h"

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) return 2;
    HMODULE mod = LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!mod) { printf("map failed %lu\n", GetLastError()); return 1; }
    DWORD t0 = GetTickCount();
    uint8_t* fn = findByProfilerSignature(mod, "virtual void __cdecl DataDrivenRenderer::render(BaseActorRenderContext &, ActorRenderData &)");
    DWORD ms = GetTickCount() - t0;
    unsigned long long got = fn ? (unsigned long long)(fn - (uint8_t*)mod) : 0, want = wcstoull(argv[2], nullptr, 16);
    printf("found +0x%llx (expected +0x%llx) in %lu ms: %s\n", got, want, ms, got == want ? "OK" : "WRONG");
    return got == want ? 0 : 1;
}
