#include "hurttilt.h"
#include "config.h"
#include "log.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {

// The hooks run on the render thread; the lock just keeps this safe if that ever changes.
SRWLOCK g_lock = SRWLOCK_INIT;
struct Guard {
    Guard() { AcquireSRWLockExclusive(&g_lock); }
    ~Guard() { ReleaseSRWLockExclusive(&g_lock); }
};

double nowMs() {
    static LARGE_INTEGER freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return double(c.QuadPart) * 1000.0 / double(freq.QuadPart);
}

int randomBit() {
    static bool seeded = [] { LARGE_INTEGER c; QueryPerformanceCounter(&c); std::srand(unsigned(c.QuadPart)); return true; }();
    (void)seeded;
    return std::rand() & 1;
}

// ---- eye tracking (for the knockback direction) ----
// Three camera objects update every frame: first person plus the two third-person cameras
// ~4 blocks behind and in front, so the componentwise median of their positions is the eye.
struct Cam { void* self = nullptr; double t = 0; V3 pos{}; Quat q{ 0, 0, 0, 1 }; };
Cam g_cams[8];

struct Sample { double t; float x, z; };
Sample g_hist[128];
int g_histN = 0, g_histHead = 0;
double g_lastHistT = 0;

bool eye(double now, V3& out, Quat& qOut) {
    Cam* live[8];
    int n = 0;
    for (auto& c : g_cams) if (c.self && now - c.t < 60.0) live[n++] = &c;
    if (n == 0) return false;
    float xs[8], ys[8], zs[8];
    for (int i = 0; i < n; i++) { xs[i] = live[i]->pos.x; ys[i] = live[i]->pos.y; zs[i] = live[i]->pos.z; }
    std::sort(xs, xs + n); std::sort(ys, ys + n); std::sort(zs, zs + n);
    out = { xs[n / 2], ys[n / 2], zs[n / 2] };
    Cam* best = live[0];
    float bestD = 1e30f;
    for (int i = 0; i < n; i++) {   // the camera closest to the median is the first-person one
        float d = std::fabs(live[i]->pos.x - out.x) + std::fabs(live[i]->pos.y - out.y) + std::fabs(live[i]->pos.z - out.z);
        if (d < bestD) { bestD = d; best = live[i]; }
    }
    qOut = best->q;
    return true;
}

bool eyeAt(double t, float& x, float& z) {   // newest history sample at or before t
    bool found = false;
    double bestT = -1;
    for (int i = 0; i < g_histN; i++) {
        const Sample& s = g_hist[i];
        if (s.t <= t && s.t > bestT) { bestT = s.t; x = s.x; z = s.z; found = true; }
    }
    return found;
}

// ---- current hit ----
double g_lastGameTilt = -1e9;   // last time the game applied a tilt
double g_hitT = 0;              // when this hit started (0 = none yet)
double g_lockT = 0;             // when hurtDir became known
float  g_prevAngle = 0;         // game's tilt size on its previous call
bool   g_locked = false, g_death = false;
float  g_hurtDir = 0;           // radians
V3     g_p0{}; float g_v0x = 0, g_v0z = 0; Quat g_q0{ 0, 0, 0, 1 };
float  g_lastSide = 0;          // mode 4: 0 = attacker on the left, 1 = right

bool needsKnockback() { return g_cfg.hurtcamDirMode == 2 || g_cfg.hurtcamDirMode == 4; }

void lock(double now, float deg) {
    g_hurtDir = deg * DEG;
    g_locked = true;
    g_lockT = now;
}

// Once the eye has drifted >= 0.15 blocks off its own predicted path, that drift is the
// knockback; the attacker is the opposite way. hurtDir = atan2(attacker forward, attacker
// left), exactly like the old damage code. No knockback within 150 ms -> random 0 / 180.
void tryKnockback(double now) {
    if (g_locked || !needsKnockback()) return;
    V3 e; Quat q;
    if (!eye(now, e, q)) return;
    double el = now - g_hitT;
    float pushX = e.x - (g_p0.x + g_v0x * float(el));
    float pushZ = e.z - (g_p0.z + g_v0z * float(el));
    float dist = std::sqrt(pushX * pushX + pushZ * pushZ);
    if (dist >= 0.15f) {
        V3 right = qrot(g_q0, { 1, 0, 0 }), fwd = qrot(g_q0, { 0, 0, -1 });   // camera forward = local -Z
        float rl = std::sqrt(right.x * right.x + right.z * right.z), fl = std::sqrt(fwd.x * fwd.x + fwd.z * fwd.z);
        float r = (pushX * right.x + pushZ * right.z) / (rl > 1e-6f ? rl : 1.0f);
        float f = (pushX * fwd.x + pushZ * fwd.z) / (fl > 1e-6f ? fl : 1.0f);
        float deg = std::atan2(-f, r) / DEG;            // attacker = -push
        if (g_cfg.hurtcamDirFlip) deg = 180.0f - deg;   // mirror left <-> right
        if (g_cfg.hurtcamPitchFlip) deg = -deg;         // mirror front <-> back (front hits: +90 -> -90 = dip down)
        lock(now, deg);
        if (g_cfg.diag) logf("HURT knockback %.2f blocks (right %+.2f, fwd %+.2f) after %.0f ms -> hurtDir %+.1f deg",
                             dist, r, f, el, deg);
    } else if (el > 150.0) {
        float deg = randomBit() ? 180.0f : 0.0f;
        lock(now, deg);
        if (g_cfg.diag) logf("HURT no knockback after %.0f ms -> random hurtDir %.0f deg", el, deg);
    }
}

// hurtDir to draw with right now (radians)
float axisNow(double now) {
    switch (g_cfg.hurtcamDirMode) {
    case 3:
        return g_cfg.hurtcamDirDeg * DEG;   // fixed, read live
    case 4: {
        // Starts as a pure dip (-90, right for either side) and slides over 60 ms to down+left
        // (-dip) or down+right (-(180 - dip)) once the side is known: both lie in [-180, 0],
        // so it never swings through the other side. Hits from straight ahead / behind keep
        // the previous side.
        const float start = -90.0f * DEG;
        if (!g_locked) return start;
        float c = std::cos(g_hurtDir);
        if (std::fabs(c) >= 0.2f) g_lastSide = c >= 0 ? 0.0f : 1.0f;
        float dip = g_cfg.hurtcamDipDeg * DEG;
        float target = g_lastSide == 0.0f ? -dip : -(PI_F - dip);
        float w = std::clamp(float((now - g_lockT) / 60.0), 0.0f, 1.0f);
        return start + (target - start) * w;
    }
    default:
        return g_hurtDir;   // 0: always 0, 1: random 0/180, 2: toward the attacker
    }
}

} // namespace

void hurttilt::onCamera(void* self, const V3& pos, const Quat& qPre) {
    Guard g;
    double now = nowMs();
    int slot = -1;
    for (int i = 0; i < 8; i++) if (g_cams[i].self == self) { slot = i; break; }
    if (slot < 0) {   // new camera object: a free slot, else the stalest
        double oldest = 1e300;
        for (int i = 0; i < 8; i++) {
            if (!g_cams[i].self) { slot = i; break; }
            if (g_cams[i].t < oldest) { oldest = g_cams[i].t; slot = i; }
        }
        g_cams[slot].self = self;
    }
    g_cams[slot].t = now;
    g_cams[slot].pos = pos;
    g_cams[slot].q = qPre;

    if (now - g_lastHistT >= 8.0) {   // eye history at up to ~120 Hz
        V3 e; Quat q;
        if (eye(now, e, q)) {
            g_hist[g_histHead] = { now, e.x, e.z };
            g_histHead = (g_histHead + 1) % 128;
            if (g_histN < 128) g_histN++;
            g_lastHistT = now;
        }
    }
}

void hurttilt::onGameTilt(float gameAngleDeg) {
    Guard g;
    double now = nowMs();
    // New hit: the game's tilt starts after a pause, or rises from ~0 again (in PvP combos the
    // next hit's tilt starts ~80 ms after the previous one fades, so a pause alone isn't enough).
    bool newHit = (now - g_lastGameTilt > 60.0) ||
                  (g_prevAngle < 1.0f && gameAngleDeg >= 1.0f && now - g_hitT > 250.0);
    if (newHit) {
        g_hitT = now;
        g_locked = false;
        g_death = false;
        if (needsKnockback()) {
            V3 e; Quat q;
            if (eye(now, e, q)) {
                g_p0 = e;
                g_q0 = q;
                float px, pz;
                if (eyeAt(now - 100.0, px, pz)) { g_v0x = (e.x - px) / 100.0f; g_v0z = (e.z - pz) / 100.0f; }
                else { g_v0x = g_v0z = 0; }
            }
        } else {
            lock(now, (g_cfg.hurtcamDirMode == 1 && randomBit()) ? 180.0f : 0.0f);
        }
    }
    g_lastGameTilt = now;
    g_prevAngle = gameAngleDeg;
    if (gameAngleDeg > 20.0f) g_death = true;   // hurt tilts stay <= 14 deg; the death tilt goes to 40
    tryKnockback(now);
}

hurttilt::Action hurttilt::current(float& rollRad, float& dRad) {
    Guard g;
    if (!g_cfg.hurtcam || g_death || g_hitT == 0) return Action::Pass;
    double now = nowMs();
    bool gameTilting = now - g_lastGameTilt < 120.0;

    // Mode 2 waits for the attacker direction (holding the camera level meanwhile) so a front
    // hit doesn't start as a roll and snap into a nod; every other mode starts at the hit.
    bool waits = g_cfg.hurtcamDirMode == 2;
    if (waits && !g_locked) return gameTilting ? Action::Level : Action::Pass;

    double dur = std::max(50.0f, g_cfg.hurtcamDurationMs);
    double t = (now - (waits ? g_lockT : g_hitT)) / dur;
    if (t > 1.0) return gameTilting ? Action::Level : Action::Pass;   // ours is done: hide the rest of the game's

    float f = float(1.0 - t);
    rollRad = 14.0f * DEG * g_cfg.hurtcamStrength * std::sin(f * f * f * f * PI_F);
    dRad = axisNow(now);
    return Action::Apply;
}
