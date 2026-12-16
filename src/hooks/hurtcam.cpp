// Hurt camera hooks. The current game applies its hurt/death tilt in two places:
//   A  FUN_1453a1430  matrix path:     (self, float[16] glm transform in/out, partialTicks)
//                     tilts the first-person hand / held item.
//   B  FUN_146f2f190  quaternion path: (self, ?, query); rotates the camera object's quaternion
//                     at +0x30 = the world view. Camera object: +0x40 position, +0x50 FOV (rad).
// Both hooks call the original, report the game's tilt to hurttilt (hit trigger / death), then
// overwrite the result with OldFeel's tilt on the paths hurtcam_paths enables, and keep the
// other path level. See docs/ANALYSIS.md for how all of this was found.

#include <MinHook.h>
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "hooks.h"
#include "../config.h"
#include "../hurttilt.h"
#include "../log.h"
#include "../sigscan.h"

// Current game (GDK, vanilla layers up to 1.26.65; exe checked 2026-12-11). Prologue bytes only,
// unique in .text. After a game update, regenerate them if the log says "not found"
// (README: "After a game update").
static const char* SIG_A =
    "56 57 55 53 48 81 EC C8 00 00 00 44 0F 29 8C 24 B0 00 00 00 44 0F 29 84 24 A0 00 00 00 "
    "0F 29 BC 24 90 00 00 00 0F 29 B4 24 80 00 00 00 0F 28 F2";
static const char* SIG_B =
    "41 57 41 56 56 57 53 48 81 EC D0 00 00 00 44 0F 29 A4 24 C0";

constexpr int PATH_QUAT = 1, PATH_MATRIX = 2;   // hurtcam_paths bits: 1 = screen, 2 = hand/sword

using HurtCamA_t = void(__fastcall*)(void* self, void* transform, float partialTicks);
using HurtCamB_t = void(__fastcall*)(void* self, void* p2, void* query);
static HurtCamA_t oA = nullptr;
static HurtCamB_t oB = nullptr;

// ---------------- diagnostics (diag=1 / diag_dump=1) ----------------

static void logMatrixChange(float partialTicks, const float* b, const float* a) {
    char buf[1024];
    int n = snprintf(buf, sizeof(buf), "A t=%llu pt=%.4f before=[", GetTickCount64(), partialTicks);
    for (int i = 0; i < 16; i++) n += snprintf(buf + n, sizeof(buf) - n, i % 4 == 3 && i < 15 ? "%.6f | " : "%.6f ", b[i]);
    n += snprintf(buf + n, sizeof(buf) - n, "] after=[");
    for (int i = 0; i < 16; i++) n += snprintf(buf + n, sizeof(buf) - n, i % 4 == 3 && i < 15 ? "%.6f | " : "%.6f ", a[i]);
    snprintf(buf + n, sizeof(buf) - n, "]");
    logf("%s", buf);
}

static bool readFloats(const void* p, float* out, int n) {   // SEH-guarded read
    __try {
        std::memcpy(out, p, sizeof(float) * n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// first 64 floats of each camera object, 4x per second each (used to find +0x40 = position)
static void dumpCamera(void* self) {
    static void* seen[8] = {};
    static ULONGLONG last[8] = {};
    ULONGLONG now = GetTickCount64();
    int slot = -1;
    for (int i = 0; i < 8; i++) if (seen[i] == self) { slot = i; break; }
    if (slot < 0) {
        for (int i = 0; i < 8; i++) if (!seen[i]) { seen[i] = self; slot = i; break; }
        if (slot < 0) return;
    }
    if (now - last[slot] < 250) return;
    last[slot] = now;
    float f[64];
    if (!readFloats(self, f, 64)) { logf("BDUMP t=%llu read failed", now); return; }
    char buf[2048];
    int len = snprintf(buf, sizeof(buf), "BDUMP t=%llu self=%p", now, self);
    for (int i = 0; i < 64 && len < (int)sizeof(buf) - 24; i++) len += snprintf(buf + len, sizeof(buf) - len, " %d:%.4g", i * 4, f[i]);
    logf("%s", buf);
}

// ---------------- matrix path (A) ----------------
// The game's own tilt here is M' = M * Ry(-hurtDir) * Rz(-roll) * Ry(hurtDir) (glm, column-major).

static void __fastcall hkA(void* self, void* transform, float partialTicks) {
    float before[16];
    std::memcpy(before, transform, sizeof(before));
    oA(self, transform, partialTicks);
    float* after = static_cast<float*>(transform);
    bool changed = std::memcmp(before, after, sizeof(before)) != 0;
    if (changed && g_cfg.diag) logMatrixChange(partialTicks, before, after);

    float mb[3][3];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) mb[i][j] = before[j * 4 + i];
    if (changed) {   // size of the game's tilt: Mb^T * Ma
        float ma[3][3], r[3][3];
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) ma[i][j] = after[j * 4 + i];
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r[i][j] = mb[0][i] * ma[0][j] + mb[1][i] * ma[1][j] + mb[2][i] * ma[2][j];
        hurttilt::onGameTilt(qangleDeg(quatFromMat3(r)));
    }

    float roll = 0, d = 0;
    hurttilt::Action act = hurttilt::current(roll, d);
    if (act == hurttilt::Action::Pass) return;
    std::memcpy(after, before, sizeof(before));                    // level
    if (act == hurttilt::Action::Level || !(g_cfg.hurtcamPaths & PATH_MATRIX)) return;

    float rn[3][3], mn[3][3];
    mat3FromQuat(qmul(qmul(qaxis(0, 1, 0, -d), qaxis(0, 0, 1, -roll)), qaxis(0, 1, 0, d)), rn);
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) mn[i][j] = mb[i][0] * rn[0][j] + mb[i][1] * rn[1][j] + mb[i][2] * rn[2][j];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) after[j * 4 + i] = mn[i][j];
}

// ---------------- quaternion path (B) ----------------
// The game's own tilt here is q' = q * Ry(hurtDir) * Rz(roll) * Ry(-hurtDir). This is the world
// view. (The game also copies this camera's direction into the player's look via
// update_player_from_camera; a pure roll can't change the aim, whether a dip does was never
// settled: the one aim drop seen in a log also appeared without any OldFeel tilt, in PvP.)

static void __fastcall hkB(void* self, void* p2, void* query) {
    if (g_cfg.diagDump) dumpCamera(self);
    float* q = reinterpret_cast<float*>(static_cast<char*>(self) + 0x30);
    const Quat qb{ q[0], q[1], q[2], q[3] };
    oB(self, p2, query);

    const float* p = reinterpret_cast<const float*>(static_cast<char*>(self) + 0x40);
    hurttilt::onCamera(self, V3{ p[0], p[1], p[2] }, qb);   // eye tracking for the knockback

    const Quat qa{ q[0], q[1], q[2], q[3] };
    if (std::memcmp(&qb, &qa, sizeof(Quat)) != 0) {
        if (g_cfg.diag) logf("B t=%llu before=[%.6f %.6f %.6f %.6f] after=[%.6f %.6f %.6f %.6f]",
                             GetTickCount64(), qb.x, qb.y, qb.z, qb.w, qa.x, qa.y, qa.z, qa.w);
        hurttilt::onGameTilt(qangleDeg(qmul(qconj(qb), qa)));
    }

    float roll = 0, d = 0;
    hurttilt::Action act = hurttilt::current(roll, d);
    if (act != hurttilt::Action::Pass) {
        Quat qn = qb;                                                  // level
        if (act == hurttilt::Action::Apply && (g_cfg.hurtcamPaths & PATH_QUAT))
            qn = qmul(qmul(qmul(qb, qaxis(0, 1, 0, d)), qaxis(0, 0, 1, roll)), qaxis(0, 1, 0, -d));
        q[0] = qn.x; q[1] = qn.y; q[2] = qn.z; q[3] = qn.w;
    }
    maybeReloadConfig();
}

// ---------------- install ----------------

static bool hookOne(const char* name, const char* sig, void* detour, void** orig) {
    void* target = sigscan(sig);
    if (!target) { logf("%s: signature not found, skipped (game updated?)", name); return false; }
    if (MH_CreateHook(target, detour, orig) != MH_OK) { logf("%s: MH_CreateHook failed", name); return false; }
    logf("%s: hooked at %p", name, target);
    return true;
}

int installHurtCam() {
    int n = 0;
    if (hookOne("hurtcam A (matrix)", SIG_A, reinterpret_cast<void*>(&hkA), reinterpret_cast<void**>(&oA))) n++;
    if (hookOne("hurtcam B (quaternion)", SIG_B, reinterpret_cast<void*>(&hkB), reinterpret_cast<void**>(&oB))) n++;
    return n;
}
