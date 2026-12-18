// Entity culling (cull_entities): hooks DataDrivenRenderer::render(BaseActorRenderContext&, ActorRenderData&),
// the per-entity draw for data-driven entities (nearly every mob and player).
//
// Found without byte signatures: the function's profiler zone record holds a pointer to its signature
// string, so string -> record -> the code that references the record -> its function (unwind tables).
//
// Stage 1 (this file today): measuring only. With cull_entities=1 it logs, for the first 30 s, how
// many entity draws happen per second, which renderers are the player's (never to be culled), and a
// few draw positions, so the layout can be confirmed in game before anything is skipped.
//
// ActorRenderData (1.26.71): +0x00 Actor* (may be null), +0x10 Vec3 draw position (camera-relative).
#include <windows.h>
#include <MinHook.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include "../config.h"
#include "../log.h"
#include "hooks.h"
#include "../profsig.h"

namespace {

const char SIG_RENDER[] = "virtual void __cdecl DataDrivenRenderer::render(BaseActorRenderContext &, ActorRenderData &)";

// ---------------- player renderer detection ----------------

bool readSafe(const void* p, void* out, size_t n) {
    __try { memcpy(out, p, n); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// an MSVC std::string at p holding exactly "minecraft:player"?
bool isPlayerString(const uint8_t* p) {
    static const char want[] = "minecraft:player";
    uint64_t f[4];
    if (!readSafe(p, f, sizeof(f))) return false;
    if (f[2] != 16 || f[3] < 16 || f[3] > 4096) return false;    // size 16 means heap storage
    char buf[16];
    return readSafe(reinterpret_cast<const void*>(f[0]), buf, 16) && memcmp(buf, want, 16) == 0;
}

// looks for that string in the renderer object or one pointer deep
bool rendererIsPlayer(const uint8_t* self) {
    for (size_t off = 0; off < 0x600; off += 8) {
        if (isPlayerString(self + off)) return true;
        uint64_t q;
        if (!readSafe(self + off, &q, 8) || q < 0x10000 || q > 0x7FFFFFFFFFFF) continue;
        const uint8_t* obj = reinterpret_cast<const uint8_t*>(q);
        for (size_t o2 = 0; o2 < 0x200; o2 += 8) if (isPlayerString(obj + o2)) return true;
    }
    return false;
}

std::mutex g_mu;
std::unordered_map<const void*, bool> g_renderers;   // renderer -> is the player's

bool playerRenderer(const void* self) {
    std::lock_guard<std::mutex> l(g_mu);
    auto it = g_renderers.find(self);
    if (it != g_renderers.end()) return it->second;
    bool p = rendererIsPlayer(static_cast<const uint8_t*>(self));
    g_renderers[self] = p;
    logf("cull: renderer %p seen (%s, %zu renderers so far)", self, p ? "PLAYER" : "not player", g_renderers.size());
    return p;
}

// ---------------- hook ----------------

using Render_t = void(__fastcall*)(void*, void*, uint8_t*);
Render_t oRender = nullptr;

std::atomic<int> g_draws{ 0 }, g_playerDraws{ 0 };
DWORD g_start = 0, g_window = 0;
int g_samples = 0;

void __fastcall hkRender(void* self, void* ctx, uint8_t* data) {
    if (g_cfg.cullEntities && data) {
        DWORD now = GetTickCount();
        if (!g_start) g_start = g_window = now;
        if (now - g_start < 30000) {
            bool player = playerRenderer(self);
            g_draws++;
            if (player) g_playerDraws++;
            float pos[3]; void* actor = nullptr;
            if (g_samples < 40 && readSafe(data, &actor, 8) && readSafe(data + 0x10, pos, 12) && (g_draws % 97) == 0) {
                g_samples++;
                logf("cull: sample %s actor %p pos (%.2f, %.2f, %.2f) dist %.1f", player ? "player" : "entity", actor,
                     pos[0], pos[1], pos[2], std::sqrt(pos[0] * pos[0] + pos[1] * pos[1] + pos[2] * pos[2]));
            }
            if (now - g_window >= 5000) {
                logf("cull: %.0f entity draws/s (%.0f of them players)", g_draws * 1000.0 / (now - g_window),
                     g_playerDraws * 1000.0 / (now - g_window));
                g_draws = 0; g_playerDraws = 0; g_window = now;
            }
        }
    }
    oRender(self, ctx, data);
}

} // namespace

int installCull() {
    uint8_t* fn = findByProfilerSignature(GetModuleHandleW(nullptr), SIG_RENDER);
    if (!fn) { logf("cull: DataDrivenRenderer::render not found (game version?)"); return 0; }
    auto base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    logf("cull: DataDrivenRenderer::render at +0x%llx", (unsigned long long)(fn - base));
    if (MH_CreateHook(fn, &hkRender, reinterpret_cast<void**>(&oRender)) != MH_OK) { logf("cull: hook failed"); return 0; }
    return 1;
}
