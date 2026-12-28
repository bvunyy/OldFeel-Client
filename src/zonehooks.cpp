#include "zonehooks.h"
#include <windows.h>
#include <MinHook.h>
#include <mutex>
#include <utility>
#include "frametimer_zones.h"
#include "log.h"
#include "profsig.h"

using namespace zones;

template <int... I> static void* detour(int id, bool countOnly, std::integer_sequence<int, I...>) {
    void* r = nullptr;
    ((I == id ? (void)(r = countOnly ? (void*)&counted<I> : (void*)&timed<I>) : (void)0), ...);
    return r;
}

std::vector<bool> hookZones(const std::vector<int>& ids) {
    static std::mutex mu;
    static bool tried[MAX]{}, hooked[MAX]{};
    std::lock_guard<std::mutex> lock(mu);
    HMODULE game = GetModuleHandleW(nullptr);
    std::vector<const TimedZone*> want;
    std::vector<const char*> sigs;
    for (const auto& z : TIMED_ZONES)
        for (int id : ids) if (z.id == id && !tried[id]) { want.push_back(&z); sigs.push_back(z.signature); tried[id] = true; }
    if (!want.empty()) {
        auto found = findZoneFunctions(game, sigs);
        for (size_t i = 0; i < want.size(); i++) {
            const TimedZone& z = *want[i];
            const ZoneFunction* pick = nullptr;
            for (const auto& f : found[i])
                if (z.isVirtual ? f.inVtable : (found[i].size() == 1 && (!z.maxSize || f.size <= z.maxSize))) { pick = &f; break; }
            MH_STATUS s = MH_ERROR_FUNCTION_NOT_FOUND;
            if (pick) {
                s = MH_CreateHook(pick->start, detour(z.id, z.countOnly, std::make_integer_sequence<int, MAX>{}), reinterpret_cast<void**>(&g_orig[z.id]));
                if (s == MH_OK) s = MH_EnableHook(pick->start);
                // the entity culling experiment hooks one of these too: then that part just isn't timed
            }
            hooked[z.id] = s == MH_OK;
            logf("zones: %s: +0x%llx, %s", z.label, pick ? (unsigned long long)(pick->start - reinterpret_cast<uint8_t*>(game)) : 0ull,
                 pick ? MH_StatusToString(s) : found[i].empty() ? "not in this game version" : "no safe match");
        }
    }
    std::vector<bool> out;
    for (int id : ids) out.push_back(id >= 0 && id < MAX && hooked[id]);
    return out;
}
