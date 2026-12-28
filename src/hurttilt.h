#pragma once
// The hurt tilt OldFeel draws (docs/ANALYSIS.md has the reverse-engineering behind it).
//
// The game's own hurt tilt is only used as the trigger ("you got hit") and to spot the death
// tilt. On each hit we draw the classic 1.16/1.18 curve ourselves:
//     roll(t) = 14 deg * hurtcam_strength * sin(f^4 * pi),   f = 1 - t / hurtcam_duration_ms
// around an axis set by hurtDir (the same rotY(-d) * roll * rotY(d) the game's code uses):
//     hurtDir 0 = lean left, 180 = lean right, -90 = dip towards the ground, between = a mix.
// hurtcam_dir_mode picks hurtDir per hit:
//     0 same side every hit       1 random left/right       2 toward the attacker (nods on
//     front/back hits)            3 fixed angle             4 attacker side + dip (default)
// The attacker's side comes from the knockback: the eye position (camera object +0x40) moves
// away from the attacker right after the hit. Death tilts (> 20 deg) are left to the game.

#include "rotation.h"

namespace hurttilt {

// Hook B, every camera object every frame: its position and its rotation before any tilt.
void onCamera(void* self, const V3& pos, const Quat& qPre);

// A hook saw the game apply a tilt this call; gameAngleDeg = size of the game's tilt.
void onGameTilt(float gameAngleDeg);

enum class Action { Pass, Level, Apply };
// What the hooks should do now. Apply: draw rollRad around the hurtDir axis dRad.
// Level: keep the camera untilted (hide the game's tilt). Pass: leave the game's result.
Action current(float& rollRad, float& dRad);

extern double (*g_clock)();   // tests only (test/hurttilt_test.cpp): milliseconds

} // namespace hurttilt
