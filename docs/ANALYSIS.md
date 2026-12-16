# OldFeel analysis

## Summary (final state, 2026-12-12)

**Hand bob (resource packs, confirmed working incl. The Hive).** The 1.16.20 walk bob
(`9.75` side, `15` up/down x `hand_bob`) is unchanged in today's game; what changed in 1.16.200
is when it plays. In the current game `variable.bob_animation` = 1 with View Bobbing OFF, and the
vanilla walk animation plays only then. OldFeel adds the same bob to `first_person.base_pose`
times `(1 - bob_animation)` (View Bobbing ON). Separate pack: 1.16 item swing + no breathing bob.

**Hurt camera, 1.16.20 / 1.18.2 / today: same formula.**
`roll = 14 deg * sin(f^4 * pi)`, `f = (hurtTime - partialTicks) / 10`, wrapped in
`rotY(-hurtDir) ... rotY(hurtDir)`; death tilt `40 - 8000 / (deathTime + partialTicks + 200)`.
1.16.20 has two copies (degrees/matrix + radians/camera), 1.18.2 one, today two
(`FUN_146f2f190` quaternion = camera object = the WORLD view, which also feeds the player's
look; `FUN_1453a1430` matrix = the first-person hand / held item). Today adds the "Damage Tilt" slider (option 0x27, `damageBobbing`) as a
multiplier and a fixed duration of 10; and the local player's hurtDir is always 0 (one side).

**OldFeel's hurtcam (DLL).** Uses the game's tilt as the hit trigger, draws its own classic curve
on both paths (screen + hand, like the game), with direction modes 0-4. Tuned by the user: mode 4 (attacker
side from the knockback + dip), strength 0.5 (7 deg), dip 75 (mostly dip, slight roll), 500 ms.
Nods toward the attacker (mode 2) caused nausea; rolls/dips don't.

Key addresses (current GDK build, exe checked 2026-12-11): signatures in `src/hooks/hurtcam.cpp`;
camera object `+0x30` quaternion, `+0x40` position, `+0x50` FOV; MobHurtTimeComponent via
`**(int**)(mob + 0x448)`; hurtDir at mob `+0x3d0`.

**Other camera effects that can change how a hit feels (2026-12-13):**
- Camera presets, 1.18.12 vs today (first person): 1.18.12 has an extra `minecraft:camera_bob`
  (besides `camera_player_bob`), removed today; `camera_sneak_offset` (-0.125, rate 0.03) removed;
  today adds `gameplay_affects_fov` (sprint/effects change FOV), `player_state_affects_rendering`,
  `camera_first_person`, `camera_offset`. `camera_shake` (freq 10, amp 5, noise 4) unchanged.
- Camera update order, 1.16.20 `0x1400f2450` and 1.18.2 `0xddb2d0`: hurtcam (always on outside
  VR; settings 0x118/0x107 only under flag +0x1099), then the view bob if View Bobbing is on
  (setting 0x17; 0x122 under the same flag).
- View bob 1.16.20 `0x1400f27b0`: phase `sin(-walkDist*pi)` (walkDist +0x208/+0x20c, bob amount
  +0x808/+0x80c, both lerped), side `sin*bob*0.65`, vertical `-|cos|*bob*1.75`, offsets scaled
  0.6 (vertical) / 0.36 (side), roll `sin*bob*1.8 deg`. Java: 0.5 / 1.0 / 3 deg.
- View bob 1.18.2 `0xddb680`: same phase, 0.65, 0.6/0.36, 1.8 deg roll; no -1.75 constant
  (abs + sign flip only), so the vertical part is most likely x1.0. Not fully certain (x86, read
  from machine code).
- View bob today: not found; it uses none of the old constant sets (two constant scans), and the
  sine-table reference pattern didn't match. Its camera systems are reached only through
  runtime-built tables (no static callers/pointers to the hurtcam functions either).
- Knockback 1.16.20 (damage fn `0x141490450`): default 0.4 at scale 1.0; special causes 0.8/2.0,
  0.12, -0.4/1.5. Today the knockback values come in a struct from the attacker side (and servers
  like The Hive set their own), so no constant comparison.
- Hypothesis for "1.18's hurt felt more towards the ground": the old view bob is driven by walk
  distance with a strong downward component; if knockback counts as walking, each hit also bobs the
  camera down. The hurtcam formula itself has no dip in any version. Unverified.
  **Ruled out by the user**: they rarely used View Bobbing and still had the down dip.
- Better explanation: with hurtDir toward the attacker (old damage code), side hits roll (matches
  the footage's side switching) and FRONT hits (most PvP hits, hurtDir ~ +90) turn the tilt into a
  pitch = the down dip. In OldFeel's mode 2 a front hit (+90) tipped the view UP (in mode 3, -90 is
  the confirmed down dip), i.e. the reverse of the user's memory, which may be why mode 2 felt bad.
  Added `hurtcam_pitch_flip` (mirror front/back: front hits dip down) and preset
  `presets/v1.18_front_dip.ini` (mode 2, pitch flip, 0.5 strength). The old camera's exact sign
  convention isn't confirmed from code; this follows the user's memory.

**1.18 look pack (2026-12-14): full resource-pack diff, 1.18.2 Appx vs today.** Today's game keeps
its vanilla packs in `__brarchive` bundles (images as PNG/TGA entries, particles in a binary `MCB`
format, everything else JSON). Results by category (effective newest-layer files):
- Textures: 3,247 shared paths; real pixel changes in 252 same-size files (Java-parity redraws:
  beds, doors, boats, potions, dyes, campfire, item frames, maps, horse armor, llamas, parrots,
  villager outfits, armor models diamond/gold, some blocks, menu panorama, a few UI/GUI sheets,
  clouds); 16 were additions only (new sprites in empty atlas space); 48 changed size (ghast, vex,
  lava, some UI) and are NOT swappable (today's models/UVs expect the new size). particles.png:
  every 1.18 sprite identical, 2 cells added. Hearts/hunger icons unchanged.
- Particles: binary today, so no diff; the pack ships the 1.18 JSON for basic_crit (1.16 layer),
  critical_hit_emitter, totem_particle/manual, breaking_item_icon/terrain (atlas unchanged, so the
  UVs still match).
- Fog: air fog identical; today adds underwater `transition_fog` (fade-in) and `volumetric` (only
  used by Vibrant Visuals). Pack ships all 70 1.18 fogs (new biomes keep theirs).
- Player/humanoid animations: only 0.1 deg leg offsets and riding legs -72 -> -81: not worth it.
- Hurt colour: player/mob render controllers don't define one (engine/shader default), only the
  creeper flash alpha changed; not reachable by a pack.
Pack: `OldFeel_1.18_look.mcpack` (sources `resource_packs/look_118`), merged textures = 1.18 pixel
wherever 1.18 had one, today's pixel elsewhere (keeps additions working).

Everything below is the chronological working log with the evidence.

---

## Appx analysis (2026-12-11)

Builds analysed (all three exes are decrypted and readable):

| File | Real version | Arch | Notes |
|---|---|---|---|
| Minecraft 1.16.20 Offical Appx File.Appx | 1.16.20 | x64 | has RTTI class names (e.g. `ItemInHandRenderer`) - easiest to reverse |
| Microsoft.MinecraftUWP_1.18.203.0 | **1.18.2** (older) | x86 | clean store build |
| Microsoft.MinecraftUWP_1.18.1201.0 ..._XBL_AUTH_PATCH | **1.18.12** (newer) | x86 | exe was modified by a third party (sign-in patch) - don't use it as the reference |

The current GDK game is x64, so byte signatures from the x86 1.18 builds will NOT carry over.
Use them only for the maths/constants. The 1.16.20 build is x64 and closer in code style.

## Data-driven (resource pack) differences

Bedrock layers `vanilla_<version>` folders on top of `vanilla`; the effective files are the newest layer.

### 1.16.20 -> 1.18 (first person)
1. **Idle breathing bob added (1.17):** `animation.player.first_person.breathing_bob`
   moves the held item up/down `sin(life_time * 45) * 0.5` while not attacking. 1.16 had none.
2. **Separate item swing added (1.17):** when holding something, the controller plays
   `first_person_attack_rotation_item` (overrides the arm swing, wobbles the item bone)
   instead of 1.16's `first_person_attack_rotation`.
3. Crossbow hold pose, eating/drinking item pose, item bone pivots, head rotation: new, minor.
4. Attack animations skipped while using an item (`item_use_normalized`).
5. **Walking hand bob with view bobbing OFF (the "1.16 hand bob"):** `first_person.walk`
   (`sin(-walk_distance*180) * hand_bob * 9.75` sideways, `-|cos| * hand_bob * 15` up/down) is the
   same in 1.16.20 and today. What changed is when it plays, in `controller.animation.player.root`:
   - 1.16.20 (`vanilla_1.16` layer): `"first_person_walk": "!variable.bob_animation"`, so it plays when view bobbing is **off**
   - 1.16.200 onward and the current game (1.21.130 layer): `"variable.bob_animation"`, so it only plays with view bobbing **on**
   - (the 1.16.200 layer alone also cut the sideways swing to `* 1.5`; 1.17.0+ is back to 9.75)
   `variable.bob_animation` is set by the engine (it isn't in any entity file), so treating it as
   the view-bobbing setting is inferred from this behaviour.

(An earlier version of these notes said the walk bob was engine code: that compared the wrong
pack layer. Bedrock uses the newest `vanilla_*` folder that contains a file.)

### Current game (GDK, `C:\XboxGames\Minecraft for Windows_1\Content`)
Its vanilla packs are bundled in `__brarchive/*.brarchive` files (magic `7d2725b1a0527026`,
u32 count, u32 version, 256-byte entries `{u8 nameLen, name, u32 offset @+248, u32 size}`, then
plain JSON). Newest player files are in the `vanilla_1.21.130` layer.

### 1.18.2 vs 1.18.12
- First person: only the shield-block pose (offhand arm height) differs.
- 1.18.12 adds data-driven camera presets `cameras/first_person.json` etc. with
  `minecraft:camera_player_bob`, `minecraft:camera_bob` and `minecraft:camera_shake`
  (frequency 10, amplitude 5, noise 4). The bob/hurt maths itself is still in the engine.
- Otherwise the player files are identical: for feel, the two 1.18s are the same game.
  Pick **1.18.2** as the reference (unmodified exe).

## Hurt camera: FOUND, identical in 1.16.20 and 1.18.2
How it was found: the `HurtTime` save/load code gives the Mob field offsets; then the functions
that read that field and load float constants (re/scripts/DumpCameraLite.java field scan +
constant scan) - only two in 1.16.20 load -14.0.

| | 1.16.20 (x64) | 1.18.2 (x86) |
|---|---|---|
| hurtTime / hurtDuration / hurtDir | +0x630 / +0x634 / +0x638 | +0x5E8 / +0x5EC / +0x5F0 |
| hurtcam functions | 0x140ad2f90 (degrees, matrix stack), 0x1400f24d0 (radians, camera orientation) | 0xddb3c0 |
| sin table | 0x143613ae0, index scale 32768 (= sin(f^4 * pi)) | 0x3e102a0, scale 32768 |

Formula (both versions, the classic one):
```
f    = (hurtTime - partialTicks) / hurtDuration
roll = -14 deg * sin(f^4 * pi)        // rotateY(-hurtDir), rotateZ(roll), rotateY(+hurtDir)
if health < 1: rotateZ(40 - 8000 / (deathTime + partialTicks + 200))   // death tilt
```
1.16.20 keeps two copies (one in degrees on a matrix stack, one in radians building the camera
orientation); 1.18.2 has one. Same constants: 14, 40, 8000, 200, 32768.
### Current game (GDK, `Minecraft for Windows_1`, analysed 2026-12-11)
Class names are stripped, and the hurt timer is now an ECS component (`MobHurtTimeComponent`,
reached via `**(int**)(mob + 0x448)`), so the field scan doesn't apply. Found by constant scan
(functions loading >= 3 of -14/14/32768/40/8000/200): two functions.

| | FUN_1453a1430 (matrix) | FUN_146f2f190 (quaternion, newer camera system) |
|---|---|---|
| hurt tilt | `-14 deg * sin(f^4*pi) * <setting value>` | `14 * sin(f^4*pi) * <scale> * deg2rad * 0.5` (half-angle) |
| f | `(hurtTime - partialTicks) / 10` (fixed, was the mob's hurtDuration) | same inputs, from a query struct |
| hurtDir | `rotY(-hurtDir) ... rotY(+hurtDir)` (hurtDir at mob+0x3d0) | same, as half-angles |
| death | `(-8000/(deathTime+partial+200) + 40) * deg2rad` | same |
| sin | table at 0x1528f9bdc, index `f^4 * pi * 10430.38` (= 32768) | same table |
| signature | `56 57 55 53 48 81 EC C8 00 00 00 44 0F 29 8C 24 B0 00 00 00 44 0F 29 84 24 A0 00 00 00 0F 29 BC 24 90 00 00 00 0F 29 B4 24 80 00 00 00 0F 28 F2` | `41 57 41 56 56 57 53 48 81 EC D0 00 00 00 44 0F 29 A4 24 C0` |

The `<setting value>` comes from a virtual call with id `0x27`, most likely the
"Camera Shake" accessibility option (`accessibility.camera_shake`); NOT confirmed.

**The `<setting value>` is "Damage Tilt"** (option id 0x27, `options.damageBobbing`, saved as
`damageBobbing`; en_US: "Damage Tilt" / "The amount of camera shake caused by being hurt").
Found by rebuilding the inline option names around `mov edx, 0x27` at 0x145b22aef in the
settings registration. 1.16.20 / 1.18.2 have no such setting (always full -14 deg). The user's
options.txt files have no `damageBobbing` line, so the default is in use; the default value
itself wasn't found statically.

**hurtDir (tilt direction):** float stores to the hurtDir offset:
- 1.16.20 (+0x638): computed only in the damage function 0x141490450: 0 by default, random
  0 or 180 with no attacker, `atan2(dz,dx)*57.2958 - yaw` with an attacker. Other writers are
  constructors/resets.
- current (+0x3d0): computed only in the damage function 0x142c26550 (same logic); the other
  10 hits are unrelated classes (timers, 4x4 matrix copies, clamps).
- Bedrock runs damage on its internal server even in singleplayer, so whether the LOCAL
  player's hurtDir ever gets the real direction depends on what the client receives/runs:
  not settled statically. The current quaternion hurtcam (0x146f2f190) takes hurtDir from a
  query object, not the mob field: the likely place a new direction source comes in.
- Settling it (and which of the two current hurtcam paths actually runs) needs a runtime
  log: hook both functions and log their inputs when hit.

**In-game test 1 (2026-12-11, singleplayer, log saved as re/test1_OldFeel.log):**
- Both hooks attached, no crash. Both paths run every frame (A ~300/s, B ~1000/s) and both
  apply the tilt.
- 11 tilt episodes, every one peaking at exactly 14.00 deg (Damage Tilt effectively 100%),
  curve = classic hurtTime 10 -> 0 shape (peak ~13.7 deg at +25..50 ms, gone by ~350 ms).
- Axis always pure Z: hurtDir = 0 on every hit, i.e. the tilt never follows the hit direction.
- 8 of 11 episodes are TWO tilts exactly 500 ms (10 ticks) apart; 3 are single. Cause not yet
  known (repeated damage vs. the game re-triggering the hurt timer).

**1.18 reference footage (user's Hive scrims montage, YouTube cU3To3zzKxQ, first 29 s):**
measured screen roll per 0.05 s from the dominant angle of near-vertical edges (Sobel,
HUD masked). Noisy (motion blur, montage), but hurt-shaped events (jump to ~10-15 deg, smooth
decay over ~0.4 s) appear with BOTH signs:
- positive: 0.60 s (+10), 5.25 s (+10), 5.95 s (+15), 9.45 s (+10, long), 10.05 s (+13)
- negative: 1.70 s (-12), 7.15 s (-15..-22), 7.70 s (-18), 23.15 s (-14..-18)
So in 1.18 the roll switched sides between hits, while today (test 1) it is always the same
side (hurtDir = 0). Consistent with the old damage code: hurtDir toward the attacker
(front -> roll one way, behind -> the other way, sides -> mostly pitch) or random 0/180 with
no attacker. Which of those the 1.18 client used can't be separated from roll alone.

**Camera object (hook B `self`), from test 2 (re/test2_OldFeel.log, 2026-12-12):**
`+0x30` quaternion (x,y,z,w), `+0x40/+0x44/+0x48` camera position (world), `+0x50` FOV in
radians (1.152 = 66 deg), `+0x54` near clip 0.025, `+0x58` far clip 2500 (= cameras/first_person.json).
Three camera objects are updated every frame: first person (eye height, y = feet + 1.62) and the
two third-person cameras ~4 blocks behind/in front, so the componentwise median of the three
positions is the eye. Camera forward = rot(q, (0,0,-1)), right = rot(q, (1,0,0)) (checked against
a forward walk).
16 mob hits: every tilt +14 deg on the same side again (one tilt per hit, ~1 s apart), and each
hit pushes the eye 1-2.5 blocks within 0.5 s in varying directions -> knockback gives the side.

**Hurt direction in the DLL (src/hurtdir.cpp):** at the start of a tilt episode, eye position
P0 and own velocity v0 (from the last 100 ms); once the eye is >= 0.15 blocks off P0 + v0*t,
push = that offset, attacker = -push, `hurtDir = atan2(attacker fwd, attacker left)` (same as the
old damage code). No push within 150 ms -> random 0/180. The hooks then replace the game's roll R
with the game's own hurtDir order: matrix path `M * Ry(-d) * R^s * Ry(d)`, quaternion path
`q * Ry(d) * R^s * Ry(-d)` (s = hurtcam_strength). Tilts longer than 700 ms (death) are untouched.
Not yet verified in game; `hurtcam_dir_flip=1` mirrors the direction if it feels reversed.

**Test 3 (2026-12-12): "way too strong" and "too quick".** The HURT log showed sensible
directions (front hits hurtDir ~+90 = pushed back, behind ~-85, one side hit +22), locked
25-70 ms after the tilt started. Front/back hits become a 14 deg NOD (pitch) instead of a roll,
and the switch from the game's roll to our direction mid-tilt was a visible snap.
**v2 of the hurtcam:** the game's tilt is only the trigger. Hold the camera level until the
direction locks, then draw the classic curve ourselves from that moment:
`roll = 14 deg * hurtcam_strength * sin(f^4 * pi)`, `f = 1 - t / hurtcam_duration_ms`.
New hit = game tilt restarts after a pause or rises from <1 deg again (PvP combos);
death = game tilt > 20 deg (pass through). Defaults strength 0.6, duration 700 ms.
config.ini is re-read live every ~2 s.

**Test 4: still way too strong; user doesn't like tilting toward the attacker** (the nods).
v3: `hurtcam_dir_mode` 0 = same side, **1 = random left/right roll (default; old no-attacker
behaviour, matches the 1.18 footage's side switching)**, 2 = toward the attacker; modes 0/1 start
the curve immediately. `hurtcam_paths` 1 = camera rotation (B) only (default), 2 = matrix (A)
only, 3 = both: the game applies the tilt on both paths, which may show it twice on screen.

**Test 5: the right-hand lean is too noticeable; in 1.18 the shake felt "more towards the
ground".** v4: `hurtcam_dir_mode=3` = fixed angle `hurtcam_dir_deg` (read live). Quaternion path,
positive roll: axis = Ry(d) * Z = (sin d, 0, cos d) in camera space; d = 0 leans left (today),
180 leans right, -90 rotates about -X = forward tips DOWN (derived, not yet confirmed in game),
mixes in between. Default -60 (mostly dip, a little left lean).

**Does 1.18 double the tilt?** 1.16.20 has two hurtcam copies (degrees/matrix + radians/camera).
1.18.2 has NO -14 deg-in-radians (-0.2443461) or 8000 deg-in-radians (139.6263) constant at all
(the two "40 deg in radians" references are unrelated), so 1.18.2 has only the matrix copy: one
14 deg tilt. The current game applies it on two paths, so vanilla today may show ~2x 1.18.
Exact 1.18 = `hurtcam_strength=1.0`, `hurtcam_duration_ms=500`, `hurtcam_paths=1` (defaults now).
Direction stays the user's preference (mode 3, -60).

**Test 6: strength 0.4 + toward the attacker (mode 2) made the user nauseous.** Log: 83 hits,
~500 ms apart in fights (no re-trigger bug), almost all from the front (hurtDir ~+90), i.e. a
vertical nod twice a second. Turned the DLL's hurtcam off (`hurtcam=0`). Added mode 4: attacker
SIDE as a pure roll (never nods): side from cos(hurtDir), hits from straight ahead/behind
(|cos| < 0.2) keep the previous side.
**Test 7: mode 4 at strength 0.4 = "good", wants it a bit stronger -> 0.5 (7 deg peak).** This is
the current default (mode 4, strength 0.5, 500 ms, paths 1).
**Then "add a stronger dip":** mode 4 now uses hurtDir = -dip (attacker left side: down + left
lean) or 180 + dip (right side: down + right lean), `hurtcam_dip_deg` (default 45: half dip, half
lean; 0 = pure roll, 90 = pure dip). Downward = axis toward -X, as derived for mode 3.
**"Feels delayed":** mode 4 used to hold level until the knockback lock (25-70 ms) and then start
the curve, so the peak came ~100-150 ms after the hit. Now mode 4 starts the curve at the hit
(g_t0) as a pure dip (hurtDir -90, valid for both sides) and slides the axis over 60 ms to
-dip (left) or -(180 - dip) (right) once the side is known; both lie in [-180, 0], no flip.

**Second 1.18 video (YouTube l5jgGUollpk, first 90 s, 0.05 s steps; roll + vertical shift):**
montage with cuts and rotation transitions, so noisier. 17 hurt-shaped roll events, 13 clean:
median peak roll 15 deg (12-25, edge noise included), median time above 3 deg 0.25 s (classic
500 ms curve: ~0.28 s), 11 of 13 on the same side, no consistent dip (vertical shift mostly
aiming that doesn't return; returning ones 3-7 deg). Both videos: full ~14 deg roll, classic
500 ms; side mostly constant here, mixed in video 1.
Applied as a "video" preset: strength 1.0, 500 ms, dir_mode 0, dip 0 (user's previous 8 deg dip
setup kept as build/Release/config_my_8deg_dip.ini).

**AIM LEAK (re/test8_aim_leak.log, 14 hurt windows, pure-dip mode 4 on the quaternion path):**
the camera's BASE orientation (logged before any tilt) sinks by ~6 deg on average (-1.8 to -9.7
per hit), lowest ~200 ms after the hit, back by ~425 ms. The quaternion path (hook B, camera
object +0x30) feeds the player's look direction (`minecraft:update_player_from_camera`,
look_mode along_camera), so any non-roll tilt there (dip, nod) moves the real aim / crosshair
direction, and on servers the head rotation. A pure roll about the view axis keeps the forward
vector, which is why the game's own tilt is harmless there. Likely contributor to the earlier
nausea with mode 2 (nods moved the actual view).
Fix under test: `hurtcam_paths=2` (draw only on the matrix path A, keep B level).
**CORRECTION:** the same base-pitch drop (~-5.5 deg at 150 ms) appears in test1 (server PvP bot,
DLL pass-through, no modification), while test2 (standing, mob hits) shows none. So the drop is
most likely the player re-aiming in PvP, not a leak. With paths=2: ~-3 deg (also PvP). The leak
is NOT established; a clean test = stand still, mouse untouched, paths=1 vs paths=2.
paths=2 (matrix path) is the visible one and looks right to the user, so it stays as the safe
choice. **WRONG (found at strength 1.0): the matrix path only tilts the first-person hand/sword;
the screen is the quaternion path.** Default is now paths=3 (both, like the game). The dip on the
screen path vs. aim question stays untested (user declined the standing-still test). Then: strength 0.5, dip_deg 75 (~6.8 deg dip + 1.8 deg roll away from the attacker side).

**Conclusion: the hurtcam formula is unchanged from 1.16.20.** Differences: the settings
multiplier and the fixed duration of 10 (normal damage uses 10 anyway). If the hurtcam *feels*
different today, it's not these constants: candidates are the hurt direction (whether the old
builds ever filled hurtDir for the local player), which camera path is active, or other effects
(camera shake, overlay). Static analysis can't tell which; it needs the user's description or an
in-game comparison.

## Engine side (still to do)
- View bob: strings `options.viewBobbing`, `gfx_viewbobbing`, `bobView`, and in 1.18.12
  `minecraft:camera_player_bob`.
- Hand walking bob: `ItemInHandRenderer` (RTTI name in 1.16.20).

## Resource pack shipped in `resource_pack/` (OldFeel_1.16_hand.mcpack, v1.0.1)
v1.0.0 replaced `controller.animation.player.root` with a vanilla copy (walk condition flipped).
Global packs sit above server packs, so on The Hive that copy replaced Hive's own root
controller and the swing animations stopped playing (bob still worked; other servers fine).
v1.0.1 overrides **animations only**, so every server's controllers stay in charge:
- `first_person.base_pose` (always plays): vanilla body/head rotation + the 1.16.20 walk bob
  (`9.75` side, `15` up/down, scaled by `hand_bob`) times `(1 - variable.bob_animation)`, so it
  only applies with view bobbing OFF; with it ON the game's own walk animation plays as usual.
- `first_person.breathing_bob`: emptied (1.16 had no idle bob).
- `first_person.attack_rotation_item`: 1.16's arm-swing curve for held items.
Caveat: a server pack that customises `base_pose` itself would lose that customisation.

**v1.0.1 did nothing anywhere** (user had no other global packs): the overrides lived in a NEW
file (`oldfeel_firstperson.animation.json`), so the vanilla `player_firstperson.animation.json`
was still loaded with the same animation ids, and vanilla's won. (So v1.0.0's breathing-bob and
item-swing overrides likely never applied either; only its controller file did.)
**v1.0.2**: ships `animations/player_firstperson.animation.json` under the vanilla path: the
current game's full file (1.21.130 layer, 18 animations) with base_pose + walk bob,
breathing_bob emptied, 1.16 attack_rotation_item. Needs refreshing when Mojang changes that file.
Risk on servers whose pack replaces the same file (e.g. custom swing animations): theirs is
replaced by ours, which could again break their swings.

**In-game tests with fresh-UUID test packs (2026-12-11):**
- TEST "arm up" (base_pose, separate file, constant rightarm +6): worked, so separate-file
  animation overrides DO apply; the file-name theory above was wrong.
- TEST 2: right hand shifted by `6 * variable.bob_animation` with View Bobbing **OFF**, and the
  `hand_bob`/`walk_distance` bob worked. So in the current game **`variable.bob_animation` = 1
  when View Bobbing is OFF**, 0 when ON. Vanilla's `"first_person_walk": "variable.bob_animation"`
  therefore already bobs the hand with View Bobbing OFF; with it ON there is no hand bob.
- v1.0.0's `"!variable.bob_animation"` made the hand bob with View Bobbing ON (the user's setting).
- v1.0.1's gate `(1 - bob_animation)` was right; it most likely never loaded because it reused
  v1.0.0's UUID (stale cached pack).

**v2.0.0 (current)**: fresh UUIDs, separate file `oldfeel_firstperson.animation.json` with three
animations: base_pose (+ walk bob x `(1 - variable.bob_animation)`, i.e. View Bobbing ON only;
OFF already gets vanilla's identical walk bob), breathing_bob emptied, 1.16 attack_rotation_item.
No controller or vanilla-file replacement.

**v2.0.0 still did nothing.** Difference from the two working test packs: the emptied
`breathing_bob` (`"bones": {}`) and the 1.16 `attack_rotation_item`. None of the game's 1,242
vanilla animations has an empty `bones` block, so the empty one probably made the game drop the
whole file (which would also explain v1.0.0's animations never applying).
**v3.0.0: split into two packs**, fresh UUIDs, sources in `resource_packs/`:
- `OldFeel_1.16_hand_bob.mcpack`: only base_pose (+ walk bob x (1 - bob_animation)), same shape
  as the working TEST 2.
- `OldFeel_1.16_swing.mcpack`: breathing_bob = rightitem position 0 (not empty) + 1.16
  attack_rotation_item.
**Confirmed by the user (2026-12-11): both v3.0.0 packs work.** Lesson: never ship an animation
with an empty `bones` block, and give a pack a fresh UUID when its structure changes.
