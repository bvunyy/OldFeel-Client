#include "hurttilt.h"
#include "config.h"
#include "log.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace {

// The hooks run on the render thread; the lock just keeps this safe if that ever changes.
SRWLOCK g_lock = SRWLOCK_INIT;
struct Guard {
    Guard() { AcquireSRWLockExclusive(&g_lock); }
    ~Guard() { ReleaseSRWLockExclusive(&g_lock); }
};

double nowMs() {
    if (hurttilt::g_clock) return hurttilt::g_clock();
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
// Normally three camera objects update every frame: first person, plus the two third-person cameras up
// to 4 blocks behind and in front of it on its line of sight. The first-person one is the eye. More can
// be alive (a server's cutscene or spectator camera, the ones of the world before), for the rest of the
// session, so the eye is picked by that layout and followed on its own; never mixed from several cameras.
struct Cam {
    void* self = nullptr; double t = 0, moved = 0; V3 pos{}; Quat q{ 0, 0, 0, 1 };
    struct Sample { double t; float x, z; } hist[32]; int n = 0, head = 0;      // every 8 ms: the last 256 ms
};
Cam g_cams[8];
void* g_eye = nullptr;                        // the camera picked last

float len(const V3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
V3 sub(const V3& a, const V3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }

// 2 = one camera behind it and one in front of it on its line of sight: the eye.
int eyeScore(const Cam& c, Cam* const* live, int n) {
    const V3 f = qrot(c.q, { 0, 0, -1 });     // camera forward = local -Z
    bool behind = false, ahead = false;
    for (int i = 0; i < n; i++) {
        if (live[i] == &c) continue;
        const V3 d = sub(live[i]->pos, c.pos);
        const float along = d.x * f.x + d.y * f.y + d.z * f.z, l = len(d);
        if (l < 0.05f || l > 4.6f || len(sub(d, { f.x * along, f.y * along, f.z * along })) > 0.3f) continue;
        (along < 0 ? behind : ahead) = true;
    }
    return behind + ahead;
}

Cam* eyeCam(double now) {
    Cam* live[8];
    int n = 0;
    for (auto& c : g_cams) if (c.self && now - c.t < 60.0) live[n++] = &c;
    if (n == 0) return nullptr;
    float xs[8], ys[8], zs[8];
    for (int i = 0; i < n; i++) { xs[i] = live[i]->pos.x; ys[i] = live[i]->pos.y; zs[i] = live[i]->pos.z; }
    std::sort(xs, xs + n); std::sort(ys, ys + n); std::sort(zs, zs + n);
    const V3 mid{ xs[n / 2], ys[n / 2], zs[n / 2] };
    Cam* best = nullptr;
    int bestScore = 0;
    for (int i = 0; i < n; i++) {
        Cam* c = live[i];
        const int s = eyeScore(*c, live, n);
        bool better = !best || s > bestScore;
        if (best && s == bestScore) {         // e.g. close to a wall, or a second, abandoned set of three
            const double newer = c->moved - best->moved;
            if (std::fabs(newer) > 500.0) better = newer > 0;
            else if (c->self == g_eye || best->self == g_eye) better = c->self == g_eye;
            else better = len(sub(c->pos, mid)) < len(sub(best->pos, mid));
        }
        if (better) { best = c; bestScore = s; }
    }
    g_eye = best->self;
    return best;
}

Cam* camOf(void* self, double now) {
    for (auto& c : g_cams) if (self && c.self == self && now - c.t < 60.0) return &c;
    return nullptr;
}

// Where the camera was about 100 ms ago; an older sample would make the speed far too high.
bool posAgo(const Cam& c, double now, Cam::Sample& out) {
    bool found = false;
    for (int i = 0; i < c.n; i++) {
        const auto& s = c.hist[i];
        if (s.t <= now - 100.0 && s.t >= now - 200.0 && (!found || s.t > out.t)) { out = s; found = true; }
    }
    return found;
}

// One line in the log when the number of live cameras settles on something new: that's what to look
// for when hits lean the wrong way for a whole session.
void noteCameras(double now) {
    static int last = 0, seen = 0, lines = 0;
    static double since = 0;
    int n = 0;
    for (const auto& c : g_cams) n += c.self && now - c.t < 60.0;
    if (n != seen) { seen = n; since = now; }
    if (n == last || now - since < 1000.0 || lines >= 40) return;
    last = n; lines++;
    logf("hurtcam: %d camera(s) active", n);
}

// ---- current hit ----
double g_lastGameTilt = -1e9;   // last time the game applied a tilt
double g_hitT = 0;              // when this hit started (0 = none yet)
void*  g_hitCam = nullptr;      // the eye camera when it started: followed until the direction is known
double g_lockT = 0;             // when hurtDir became known
float  g_low = 0;               // the game's tilt size lately, at its lowest (see onGameTilt)
double g_riseT = 0;             // since when it has been above that (0 = it isn't)
bool   g_locked = false, g_death = false;
float  g_hurtDir = 0;           // radians
V3     g_p0{}; float g_v0x = 0, g_v0z = 0; Quat g_q0{ 0, 0, 0, 1 };
float  g_lastSide = 0;          // mode 4: 0 = attacker on the left, 1 = right

// Where the player was, looked and went when the game's tilt began to climb: what the knockback is
// measured against if that turns out to be a hit.
void* g_startCam = nullptr;
V3    g_startP{}; Quat g_startQ{ 0, 0, 0, 1 }; float g_startVx = 0, g_startVz = 0;

void markStart(double now) {
    const Cam* c = eyeCam(now);
    g_startCam = c ? c->self : nullptr;
    g_startVx = g_startVz = 0;
    if (!c) return;
    g_startP = c->pos;
    g_startQ = c->q;
    Cam::Sample s{};
    if (posAgo(*c, now, s)) {
        g_startVx = (c->pos.x - s.x) / float(now - s.t);
        g_startVz = (c->pos.z - s.z) / float(now - s.t);
    }
}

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
    double el = now - g_hitT;
    float pushX = 0, pushZ = 0;
    if (const Cam* c = camOf(g_hitCam, now)) {
        pushX = c->pos.x - (g_p0.x + g_v0x * float(el));
        pushZ = c->pos.z - (g_p0.z + g_v0z * float(el));
    }
    float dist = std::sqrt(pushX * pushX + pushZ * pushZ);
    if (dist > 4.0f) g_hitCam = nullptr;     // a teleport, not a knockback
    else if (dist >= 0.15f) {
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

double (*hurttilt::g_clock)() = nullptr;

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
        g_cams[slot] = {};
        g_cams[slot].self = self;
    }
    Cam& c = g_cams[slot];
    if (now - c.t > 200.0 || len(sub(pos, c.pos)) > 4.0f) c.n = c.head = 0;      // new, paused or teleported: no speed from before
    if (std::memcmp(&c.pos, &pos, sizeof(pos)) != 0 || std::memcmp(&c.q, &qPre, sizeof(qPre)) != 0) c.moved = now;
    c.t = now;
    c.pos = pos;
    c.q = qPre;
    if (c.n == 0 || now - c.hist[(c.head + 31) % 32].t >= 8.0) {
        c.hist[c.head] = { now, pos.x, pos.z };
        c.head = (c.head + 1) % 32;
        if (c.n < 32) c.n++;
    }
    noteCameras(now);
}

void hurttilt::onGameTilt(float gameAngleDeg) {
    Guard g;
    double now = nowMs();
    // New hit: the game's tilt starts after a pause, or climbs again. In PvP combos the next hit comes
    // while the last tilt still fades, so a pause alone isn't enough. A hit climbs at 50 to 250 degrees a
    // second; the low point follows at 8, so the death tilt (about 4) and the tiny differences between
    // the cameras' and the hand's angles don't count. (A plain "went over 1 degree" did count those: now
    // and then a fading tilt started a second one, leaning somewhere random.)
    // At some ticks the game also shows one frame of slightly older, larger tilt. Real hits restart from
    // about 0, so a climb from higher up has to last longer than that one frame.
    const bool pause = now - g_lastGameTilt > 60.0;
    if (pause || now - g_hitT < 100.0) g_low = gameAngleDeg;                          // on its own way up
    else g_low = std::min(gameAngleDeg, g_low + 0.008f * float(now - g_lastGameTilt));
    if (gameAngleDeg <= g_low + 0.5f) g_riseT = 0;
    else if (g_riseT == 0) { g_riseT = now; markStart(now); }
    const bool newHit = pause || (g_riseT != 0 && (g_low < 1.0f || now - g_riseT > 25.0));
    if (newHit) {
        if (g_riseT == 0) markStart(now);
        g_hitT = g_riseT != 0 ? g_riseT : now;
        g_low = gameAngleDeg;
        g_riseT = 0;
        g_locked = false;
        g_death = false;
        if (needsKnockback()) {
            g_hitCam = g_startCam;
            g_p0 = g_startP; g_q0 = g_startQ; g_v0x = g_startVx; g_v0z = g_startVz;
        } else {
            lock(now, (g_cfg.hurtcamDirMode == 1 && randomBit()) ? 180.0f : 0.0f);
        }
    }
    g_lastGameTilt = now;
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
