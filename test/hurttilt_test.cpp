// The hurt camera against a simulated match: a player who runs, turns and gets hit from known sides, with
// the game's cameras and its own tilt played back (tiny differences between them included), and the
// situations that can happen in a long session. usage: hurttilt_test
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
#include "../src/config.h"
#include "../src/hurttilt.h"

Config g_cfg;
void logf(const char* f, ...) { (void)f; }
#ifdef OLD_CODE
double g_testNow = 0;
#else
static double g_testNow = 0;
#endif

static int bad = 0;
static void ok(bool v, const char* what) { printf("%s  %s\n", v ? "ok  " : "FAIL", what); bad += !v; }
static std::mt19937 rng(7);
static float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }

struct Result { int hits = 0, right = 0, again = 0, missed = 0; };
struct Setup {
    int fps = 240, hits = 200; double every = 900;      // ms between hits
    bool farCam = false, orbitCam = false, oldSet = false, wall = false; float tilt = 14; bool teleports = false;
};

static Result play(const Setup& s) {
    Result r;
    int objs[8];
    V3 eye{ 100, 64, 100 }; float yaw = 0, pitch = 0, walk = 0, turn = 0; V3 vel{}, push{};
    const V3 oldEye{ 96, 64, 101 };
    const double dt = 1000.0 / s.fps, start = g_testNow + 2000;
    double hitT = -1e9, nextTurn = 0; int done = 0; float want = 0, rollMin = 0, degBefore = 0; bool judged = true, started = false, jumped = true;
    while (done < s.hits || g_testNow - hitT < 700) {
        g_testNow += dt;
        const double now = g_testNow;
        if (now > nextTurn) { nextTurn = now + rnd(150, 500); walk = rnd(-3.1f, 3.1f); turn = rnd(-0.004f, 0.004f); }
        yaw += turn * (float)dt; pitch = 0.4f * std::sin((float)now / 900);
        const float sec = (float)dt / 1000;
        // running changes gradually, knockback is sudden and dies off
        vel.x += (4.3f * std::cos(walk) - vel.x) * sec * 1.5f; vel.z += (4.3f * std::sin(walk) - vel.z) * sec * 1.5f;
        push.x *= std::exp(-sec * 5); push.z *= std::exp(-sec * 5);
        eye.x += (vel.x + push.x) * sec; eye.z += (vel.z + push.z) * sec;
        if (done < s.hits && now > start && now - hitT >= s.every) {
            hitT = now - rnd(0, (float)dt); done++; r.hits++; judged = false; started = false; jumped = false; rollMin = 1e9f;      // hits land anywhere between two frames
            const float a = rnd(-3.14f, 3.14f);
            push = { 8 * std::cos(a), 0, 8 * std::sin(a) };
            const float right = std::cos(yaw) * push.x - std::sin(yaw) * push.z, fwd = -std::sin(yaw) * push.x - std::cos(yaw) * push.z;
            want = std::atan2(-fwd, right);
        }
        if (s.teleports && !jumped && now - hitT > 400) { eye.x += 300; eye.z -= 200; jumped = true; }

        const Quat q = qmul(qaxis(0, 1, 0, yaw), qaxis(1, 0, 0, pitch)), qBack = qmul(q, qaxis(0, 1, 0, PI_F));
        const V3 f = qrot(q, { 0, 0, -1 });
        const float back = s.wall ? 0.6f : 4.0f;
        std::vector<std::pair<V3, Quat>> cams{ { { eye.x - f.x * back, eye.y - f.y * back, eye.z - f.z * back }, q },
                                               { { eye.x + f.x * 4, eye.y + f.y * 4, eye.z + f.z * 4 }, qBack }, { eye, q } };
        if (s.farCam) cams.push_back({ { 500, 120, 500 }, Quat{ 0, 0, 0, 1 } });
        if (s.orbitCam) { float o = (float)now / 700; cams.push_back({ { eye.x + 9 * std::cos(o), eye.y + 5, eye.z + 9 * std::sin(o) }, qaxis(0, 1, 0, o) }); }
        if (s.oldSet) for (float d : { -4.0f, 4.0f, 0.0f }) cams.push_back({ { oldEye.x, oldEye.y, oldEye.z + d }, qaxis(0, d > 0 ? 1.0f : 0.0f, 0, d > 0 ? PI_F : 0) });
        const double t = now - hitT;
        const float g = t < 500 ? (float)(1 - t / 500) : 0, tilt = s.tilt * std::sin(g * g * g * g * PI_F);
        // the frame after a tick now and then still shows the cameras the tick's start (seen in recorded games)
        const bool lag = t < 500 && std::fmod(t, 50) >= 20 && std::fmod(t - dt, 50) < 20 && t > 100 && done % 2;
        const float gl = (float)(1 - std::floor(t / 50) * 50 / 500), shown = lag ? s.tilt * std::sin(gl * gl * gl * gl * PI_F) : tilt;
        float roll = 0, d = 0; hurttilt::Action act{};
        for (size_t i = 0; i < cams.size(); i++) {
            hurttilt::onCamera(&objs[i], cams[i].first, cams[i].second);
            if (t < 500) hurttilt::onGameTilt(std::fabs(shown + rnd(-0.004f, 0.004f)));
            act = hurttilt::current(roll, d);
        }
        if (t < 500) hurttilt::onGameTilt(std::fabs(tilt + rnd(-0.004f, 0.004f)));      // the hand, after the cameras
        const float deg = act == hurttilt::Action::Apply ? std::fabs(roll) / DEG : 0;
        const bool climbing = deg > degBefore;                // not the last hit's tilt, still fading
        degBefore = deg;
        if (deg > 2 && climbing && !judged && t < 300) {
            judged = started = true;
            float e = std::fabs(std::remainder(d - want, 2 * PI_F)) / DEG;
            r.right += e < 35;
        }
        if (!judged && t >= 300) { judged = true; r.missed++; }
        if (started && s.every > 750 && t > 360) { rollMin = std::min(rollMin, deg); if (deg > rollMin + 1) { r.again++; started = false; } }
    }
    g_testNow += 3000;
    return r;
}

static void run(const char* what, const Setup& s) {
    Result r = play(s);
    char b[200]; snprintf(b, sizeof(b), "%-48s %3d hits: %3d%% right side, %d missed, %d tilted twice", what, r.hits, 100 * r.right / r.hits, r.missed, r.again);
    ok(r.right >= r.hits * 0.9 && r.missed == 0 && r.again == 0, b);
}

int main() {
#ifndef OLD_CODE
    hurttilt::g_clock = [] { return g_testNow; };
#endif
    g_testNow = 1e6;
    g_cfg.hurtcamDirMode = 2; g_cfg.hurtcamStrength = 1; g_cfg.hurtcamDurationMs = 500;
    run("normal match, 240 FPS", {});
    { Setup s; s.fps = 60; run("60 FPS", s); }
    { Setup s; s.fps = 30; run("30 FPS", s); }
    { Setup s; s.fps = 600; s.hits = 400; run("600 FPS", s); }
    { Setup s; s.every = 500; run("combo, a hit every 500 ms", s); }
    { Setup s; s.every = 300; run("fast combo, a hit every 300 ms", s); }
    { Setup s; s.every = 170; run("very fast combo, a hit every 170 ms", s); }
    { Setup s; s.wall = true; run("back against a wall", s); }
    { Setup s; s.tilt = 2.8f; run("Damage Tilt slider at 20%", s); }
    { Setup s; s.farCam = true; run("a cutscene camera left running far away", s); }
    { Setup s; s.orbitCam = true; run("a spectator camera circling the player", s); }
    { Setup s; s.oldSet = true; run("the three cameras of the last world still there", s); }
    { Setup s; s.oldSet = s.farCam = true; run("all of those", s); }
    { Setup s; s.teleports = true; run("teleported between hits", s); }
    run("normal match again afterwards", {});

    // death: the game's tilt climbs slowly to 40 degrees; must not count as hits
    {
        double t0 = g_testNow; int obj; float roll, d, most = 0; g_testNow += 1000; t0 = g_testNow;
        bool passes = false;
        for (; g_testNow - t0 < 15000; g_testNow += 4) {
            float ticks = (float)(g_testNow - t0) / 50;
            hurttilt::onCamera(&obj, { 0, 0, 0 }, { 0, 0, 0, 1 });
            hurttilt::onGameTilt(40 - 8000 / (ticks + 200));
            auto a = hurttilt::current(roll, d);
            if (g_testNow - t0 > 700 && a == hurttilt::Action::Apply) most = std::max(most, std::fabs(roll) / DEG);
            passes = a == hurttilt::Action::Pass;
        }
        ok(most == 0 && passes, "dying: no extra hits, and the game's own death tilt shows");
    }
    printf(bad ? "%d FAILED\n" : "all passed\n", bad);
    return bad;
}
