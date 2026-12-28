# OldFeel

Visual-only mod for Minecraft Bedrock on Windows (GDK) that brings back the 1.16 / 1.18 feel:

| Part | What it does | How |
|---|---|---|
| `OldFeel_1.16_hand_bob.mcpack` | 1.16.20 walking hand bob, also with View Bobbing **on** | resource pack |
| `OldFeel_1.16_swing.mcpack` | 1.16 arm swing when holding an item, no idle breathing bob | resource pack |
| `OldFeel_All_in_one.mcpack`, `OldFeel_All_in_one_JavaAnims.mcpack` | all the 1.16 / 1.18 packs in one; the second goes with the Java 1.7 Animations pack | resource pack |
| `OldFeel_1.18_look.mcpack` | 1.18.2 textures where Mojang redrew them since, 1.18 crit/totem/item-break particles, 1.18 fog | resource pack |
| `OldFeel.dll` | old-style hurt camera: tilt size, length and direction you choose | injected DLL |

The packs and the DLL are independent: use either or both. The packs only override animations
(no controllers), so they also work on servers with their own packs, e.g. The Hive.

## Licence and credits
OldFeel is free software under the **GNU GPL v3** (see `LICENSE`).
- **ESTN Shaders**: Copyright (C) 2020 FlameRender Studios (Eldeston), GPL-3.0,
  https://github.com/Eldeston/ESTN-Shaders. `shaders/estn/` is a port of it to RenderDragon.
  Its author asks that it is not reposted on McpeDL.
- **MinHook** (BSD 2-Clause, Tsuda Kageyu), downloaded by CMake at configure time.
- Minecraft textures in `resource_packs/look_118` and `client_packs` are © Mojang / Microsoft.
  OldFeel is not affiliated with or endorsed by Mojang or Microsoft. No game binaries or shader
  files from the game are included: the client builds the shader files on each player's PC from
  their own game.

## Building
Windows, Visual Studio 2022 (or its Build Tools) with the C++ workload, CMake 3.20+:

    cmake -S . -B build -A x64
    cmake --build build --config Release

The result is `build\Release\OldFeelClient.exe`, a single exe with the DLL, packs and shader kits
inside. Rebuilding the shader kits (`tools/build_estn.py`, `tools/build_sky.py`) also needs
Python 3, the Windows SDK (`dxc.exe`, `dxil.dll`) and the game installed.

## The client (recommended)
Since v1.1 the window is custom-drawn (`client/ui.cpp`, Direct2D + DirectWrite, dark theme, per-monitor
DPI): tabs Visuals / Sky and shaders / Hurt cam / Game / PC / Wi-Fi / Themes, with Play, Inject and the status line fixed
at the bottom. `client/main.cpp` keeps all the logic; it reads and sets the controls through `ui::`.
Checked 2026-12-18: every tab drawn, dropdowns open, and clicks saved to config.ini as expected.

`build\Release\OldFeelClient.exe` does everything from one window; nothing to import by hand.
Keep the whole `build\Release` folder together (client, `OldFeel.dll`, `config.ini`, `packs\`).

- **Visuals** (hand bob normal / for the Java 1.7 Animations pack, item swing, 1.18 first person,
  1.18 look, 1.18 sky, stronger hurt colour) + **Apply visuals** (game closed): copies the client's packs into
  `%APPDATA%\Minecraft Bedrock\Users\Shared\games\com.mojang\development_resource_packs\OldFeel_*`
  and makes the chosen ones the top entries of the selected profile's
  `global_resource_packs.json` (last-used profile by default). Every other pack entry is kept as it
  was (subpack choices included); manually imported OldFeel packs are switched off there (not
  deleted); a backup is written as `global_resource_packs.json.oldfeel_backup`.
- **Hurt cam**: every setting as checkbox / slider / dropdown, written to `config.ini` at once,
  so the injected DLL applies it live.
- **Play**: starts Minecraft (`minecraft:` link), waits for it and injects the DLL.
  **Inject into running game**: for a game you started yourself.

The client's packs (`client_packs\`, copied to `packs\` on build) are the same as the
`.mcpack` files below but with their own fixed IDs and "OldFeel Client:" names, so they never
clash with packs imported by hand. `test\packs_test.cpp` runs the pack logic against a fake
Users folder (`OLDFEEL_USERS_DIR`).

## Resource packs
Double-click a `.mcpack` to import it, then activate it under Settings > Global Resources.

**With the "Java 1.7 Animations" pack (ambient, v2.5.1):** use `OldFeel_1.16_hand_bob_JavaAnims.mcpack`
instead of the normal hand-bob pack, and put it ABOVE the Java pack. That pack drops the
first-person walk animation and never updates `v.hand_bob`, so this version computes its own
smoothed bob amount (same formula as vanilla) inside `first_person.base_pose` (the Java pack's
`base_pose` is identical to vanilla's, so nothing of it is lost) and bobs with View Bobbing on
and off. If it shows no bob, use the `_simple` fallback (no smoothing variable). The OldFeel
swing pack has no effect with the Java pack (its controller doesn't use those animations).
Sources are in `resource_packs/`. Rules learned the hard way: never ship an animation with an
empty `"bones": {}` (Minecraft drops the whole file), and give a pack new UUIDs when its
structure changes (Minecraft caches packs by UUID).

## Hurt camera DLL

### Build
Needs Visual Studio 2022 Build Tools (C++ workload) and CMake. MinHook is downloaded at configure time.

    cmake -S . -B build -G "Visual Studio 17 2022" -A x64
    cmake --build build --config Release

Output in `build/Release`: `OldFeel.dll`, `OldFeelLauncher.exe`, and `config.ini` (copied only
if there isn't one yet, so a rebuild never overwrites your tuning). Close Minecraft before
rebuilding: the game locks the loaded DLL.

### Run
Start Minecraft, then `build\Release\OldFeelLauncher.exe` (or the other way round: the launcher
waits for the game). `build\Release\OldFeel.log` says whether both hurtcam hooks attached.
Visual only, but servers may still ban injected clients: check their rules.

### Settings (`build\Release\config.ini`, applied live within ~2 s)
| Key | Meaning | Tuned value |
|---|---|---|
| `hurtcam` | 1 = OldFeel draws the hurt tilt, 0 = the game's own | 1 |
| `hurtcam_strength` | 1.0 = classic 14 deg | 0.5 |
| `hurtcam_duration_ms` | length of one tilt (classic 500) | 500 |
| `hurtcam_dir_mode` | 0 same side, 1 random left/right, 2 toward the attacker (nods), 3 fixed angle, 4 attacker side + dip | 4 |
| `hurtcam_dir_deg` | mode 3: 0 lean left, 180 lean right, -90 dip | -20 |
| `hurtcam_dip_deg` | mode 4: 0 pure roll ... 90 pure dip | 75 |
| `hurtcam_dir_flip` | modes 2/4: swap left and right | 0 |
| `hurtcam_pitch_flip` | mode 2: swap front and back (1 = front hits dip down, 1.18-style) | 0 |
| `hurtcam_paths` | 3 screen + hand/sword (like the game), 1 screen only, 2 hand/sword only | 3 |
| `diag` / `diag_dump` | log hits / raw camera data to `OldFeel.log` | 0 / 0 |

Presets in `presets/` (copy one over `build\Release\config.ini`): `tuned_default.ini` (the
above), `my_8deg_dip.ini` (pure 8 deg dip), `video_14lean_4dip.ini` (14 deg lean + 4 deg dip,
from the 1.18 footage).

Keep the in-game **Damage Tilt** slider above ~20%: the DLL uses the game's tilt to notice hits,
so at 0% it never triggers. Its size is set by `hurtcam_strength`, not the slider.

### How it works
The game applies its hurt tilt in two functions: a quaternion path (the camera object = the
world view, which the game also copies into the player's look) and a matrix path (the
first-person hand / held item). Both are hooked (`src/hooks/hurtcam.cpp`). The game's tilt is only used as the hit trigger and to
spot the death tilt (left alone); OldFeel then draws the classic curve
`14 deg * strength * sin(f^4 * pi)` itself (`src/hurttilt.cpp`). For the attacker's side it reads
the knockback from the camera position (camera object `+0x40`). Full story and all numbers:
`docs/ANALYSIS.md`.

A hit is a climb of the game's tilt, and the eye is the camera with another one behind and in front of
it, so leftover cameras can't bend the direction. `hurttilt_test` plays simulated matches through this
code. `OldFeel.log` notes `hurtcam: N camera(s) active` when that number changes; 3 is normal. If hits
lean the wrong way, send that log.

### After a game update
If `OldFeel.log` says `signature not found`, the hurtcam functions moved:
1. `re\run_ghidra.ps1 -Exe "<...>\Minecraft.Windows.exe" -Name current -Extra "consts:-14/14/32768/40/8000/200:3:hurtdeg"`
   lists the functions that load the hurtcam constants (needs Ghidra 12.2 + JDK 25; see the
   script header).
2. Take the first ~20-48 bytes of each hit (the one with `-14`: matrix path; with `14` and
   0.5 half-angles: quaternion path), check they're unique in `.text`, and put them in
   `SIG_A` / `SIG_B` in `src/hooks/hurtcam.cpp`.
3. If the camera object layout changed, `diag_dump=1` logs it; position was `+0x40`.

## Repository layout
| Path | |
|---|---|
| `src/` | DLL: `dllmain`, `config`, `log`, `sigscan`, `rotation` (math), `hurttilt` (the tilt), `hooks/hurtcam` |
| `launcher/` | injector (`LoadLibraryW` via `CreateRemoteThread`) |
| `resource_packs/`, `*.mcpack` | the two packs |
| `presets/` | config presets |
| `re/` | reverse-engineering tools (Ghidra script + runner, log analyzer), dumps and test logs |
| `docs/ANALYSIS.md` | findings: versions, functions, constants, tests |

## 1.18 first person / 1.18 sky (built by tools/build_118_extras.py)
Rebuild: `python -I tools/build_118_extras.py <1.18.2 data/resource_packs> <game data/resource_packs>`,
then `python -I tools/make_client_packs.py` (client copies + all `.mcpack` files), then build.

- **1.18 first person** (`OldFeel_1.18_first_person.mcpack`, animation overrides only): idle breathing
  bob pauses while you swing; item-swap dip on the offhand follows the main hand again (also while
  blocking); shield block raise at 1.18 heights; bow draw shake from the start of the draw (now only
  at full charge); no crossbow charge shake (added after 1.18).
- **1.18 sky** (`OldFeel_1.18_sky.mcpack`): the 1.18 cloud layout (changed in 1.21.90) and the 70 1.18
  fog files (fog colour / sky tint per biome). Moved out of the 1.18 look pack (now v1.2.0, which
  also halves the third-person attack body twist: the engine doubled it from x5 to x10).
- Throwing snowballs / pearls / eggs uses the normal item swing, unchanged since 1.18 in the pack
  files (and covered by the 1.16 swing). What did change is engine-side: since 1.21.100 thrown items
  are drawn slightly higher in first person. Sky colours themselves are still worked out by the
  engine from biome temperature, as in 1.18 (only the new pale garden / dappled forest / End set one).

## Fix custom skies in my packs (client/skyfix.cpp)
Today's renderer draws pack skies (`textures/environment/overworld_cubemap/cubemap_0..5.png`) with the
cube shifted vertically, so skies made for Java / the old renderer sit too high and look stretched
(MCPE-164447, closed "Won't Fix"; the community shader fix only worked on 1.20.70). With the box
ticked, **Apply visuals** finds the highest active global pack with a sky, re-draws its six faces so
that what you see through the shifted cube is the original sky, and switches that copy on above
everything as "OldFeel Client: sky fix" (development_resource_packs\OldFeel_skyfix). The pack itself
is untouched. Side effect: the menu background (same images) moves by the same amount.
- **Sky shift** = how far the game shifts the cube, in half-cube units (+ = drawn too high).
  Measure it with `OldFeel_sky_measuring_test.mcpack`: put it on top, Vibrant Visuals off, run
  `/tp @s ~ ~ ~ ~ 0` in a world with cheats, read the number of the line under the crosshair
  (each number labels the line just below it; orange lines between are 0.01 steps).
- Face layout (0 front, 1 right, 2 back, 3 left, 4 up, 5 down) checked against 40 installed packs'
  seams with `sky_test layout`. `sky_test fix <in> <out> <shift>` re-draws one cubemap by hand.

## ESTN shaders on RenderDragon (client checkbox "ESTN shaders")
ESTN Shaders (Eldeston) was written for the old engine, whose shader source packs no longer load.
OldFeel ports it to RenderDragon's compiled shaders and swaps them in at load time:
- `tools/materialbin.py` reads / patches `.material.bin` (format 26, byte-exact round trip on 157
  of the game's 158 files); `tools/shaderdump.py` dumps a material's interface and disassembly.
- `shaders/estn/*.hlsl`: Sky, SunMoon, Stars, Clouds, RenderChunk (terrain). Each keeps the game
  shader's constant layout, vertex inputs, output and bindings; RenderChunk transcribes the game's
  own variants (unpacking, fog, tint mask, alpha test, dithered fade, seasons, depth-only) and adds
  ESTN's waving plants, water waves and noise, torch light, shadows, emissive glow, tone map,
  atmospheric fog and sun beams. Settings are the #defines at the top of each file.
- `tools/shaderbuild.py` compiles every Direct3D build (SM4.0/5.0 with d3dcompiler_47, SM6.0/6.5 with
  the Windows SDK's dxc + dxil.dll signing), checks each against the game's shader (vertex inputs,
  fragment output, bindings) and its own stages against each other, and writes `shaders/out`.
  `python tools/build_estn.py` rebuilds all five; run it after a Minecraft update, then build.
- The DLL (`src/hooks/shaderswap.cpp`, config `shaders=1`, `shaders_set=estn`) intercepts the game
  opening `renderer/materials/<Name>.material.bin` and hands it `shaders/estn/<Name>.material.bin`,
  but only while the game's file still matches the fingerprint the set was built from
  (`<Name>.material.bin.src`); otherwise the game's own shader is used and OldFeel.log says to
  rebuild. Every material open is logged. Takes effect on the next game start (Play injects ~0.3 s
  after launch so the swap is in before materials load).
- Not available to the new engine's shaders, so approximated: rain in the sky (from how grey it is),
  sun vs moon (texture colour), star twinkle (fixed). Vibrant Visuals uses other materials: leave it off.
- The built files derive from Mojang's materials: keep them on this PC, don't share them.

## Giving the client to someone
`OldFeelClient.exe` is self-contained: it carries OldFeel.dll and the packs (embedded at build time
via tools/bundle.cpp + client/embedded.rc.in) and on start unpacks whatever is missing or differs
next to itself (`OldFeel.dll`, `packs\`); the status line says what it installed. A DLL in use by
the running game is left alone. Apply visuals then imports the packs into the game. Not shipped:
`config.ini` (settings; defaults are used) and the ESTN shaders (built per PC from Mojang's files;
the checkbox is greyed out until tools/build_estn.py has been run there).

## ESTN for every player (shader kit)
`python tools/build_estn.py` also writes `shaders/kit/estn.kit`: only OldFeel's own compiled
bytecode (108 unique shaders for 384 slots), keyed by shader slot plus a hash of the game code each
slot replaces. No Mojang data is in it. The kit is embedded in the client (IDR_ESTN_KIT).
When "ESTN shaders" is ticked, and again before Play, the client (`client/estn.cpp`, a C++ port of
the patcher) finds the game (remembered from the running process, else X:\XboxGames\Minecraft for
Windows*\Content on any drive), reads the player's own `.material.bin` files and splices the kit in,
writing `shaders\estn\` next to the DLL with fingerprints.

Other game versions (kit format 4, 2026-12-16; kits built on 1.26.71.1): a slot takes our code when
it holds exactly the game code and uniform table the kit was built against, or, when they differ,
when what our code relies on is unchanged: every uniform / sampler of the original table at the same
place, our vertex inputs fed (by semantic), the same fragment outputs (DXBC/DXIL ISGN/OSGN chunks),
and room after the game's constants for added uniforms (sky FogColor). A variant's vertex and
fragment shader go together; variants that don't fit keep the game's own, and the status line says
how many. Checked with `tools/fake_versions.py` (fake Content folders): changed bytecode with the
same interface takes everything (output identical); FogColor moved in RenderChunk Opaque keeps
exactly those 64 slots stock; a constant added where the sky's FogColor goes keeps LegacyCubemap
stock. `OLDFEEL_KIT_IGNORE_HASH=1` sends every slot through the interface check: on 1.26.71.1 the
output is identical to the exact-match one. NOT checked against a real other game version.
After a Minecraft update: run tools/build_estn.py, rebuild, hand out the new OldFeelClient.exe.
Test switch: `OldFeelClient.exe --prepare-estn <out dir> [game Content dir]` (writes status.txt).
(This replaces the per-PC note above: the checkbox is now available wherever the client has a kit.)

## Sky shader (LegacyCubemap) — "Fix custom skies" prefers it
`shaders/sky/LegacyCubemap.hlsl`, built by `python tools/build_sky.py` into `shaders/kit/sky.kit`
(embedded as IDR_SKY_KIT; the client writes `shaders\sky\` from the player's own game file; DLL
config `sky_shader=1`, set by Apply visuals when it works, else the image re-draw fallback is used).
- Height: in game (CubemapRotation[0].z == 0, i.e. not the rotating menu panorama) the cube moves up
  0.205, RenderDragonCubemapFix's offset that matches Java. The Sky shift slider only matters for
  the image fallback.
- Four-sky sheets (Luz and other old-engine sky packs: 2x2 day / night / sunset / blank white per
  face, chosen by the pack's own legacy shader): detected per face from the white quarter, and
  day / sunset / night blended like those packs did, from FogColor. The sky cube material gets no
  FogColor, so the build appends a FogColor entry to each fragment shader's bgfx uniform table
  (kit v3 carries table additions + the new constant buffer size); bgfx keeps uniform values
  between draws, so it reads the value last set for the sky / terrain. Zero = day sky.
  Verified in game 2026-12-14 with Luz [16x] (OldFeel.log: legacycubemap -> OldFeel sky shader).
- Checked: client output byte-identical to the Python build; FogColor offsets verified per pass.

## Stop Microsoft Store auto-updates (client checkbox)
Game updates break the hurtcam signatures and the shader kits, so the client can turn off Store
auto-updates: Group Policy "Turn off Automatic Download and Install of updates" =
`HKLM\SOFTWARE\Policies\Microsoft\WindowsStore\AutoDownload` = 2. Machine-wide (all Store apps, including
their security fixes), needs admin: the client re-runs itself elevated (`--store-autoupdate off|on`,
Windows' UAC prompt). The value it replaced is kept in `OldFeelPrevAutoDownload`, and unticking
restores exactly that (or removes the policy if there was none). The checkbox shows the real
registry state. The Xbox app has its own automatic-updates setting: turn that off too (some users
report it updating games anyway). Updating stays possible by hand in the Store / Xbox app.
`client/storeupdates.cpp`; `test/store_test.cpp` checks it against HKCU\Software\OldFeelTest.

## Themes (Themes tab; client/ui.cpp)
Four looks, switched live from preview cards and remembered (`client_theme`): **Dark** (default),
**Bunny** (pastel pink, drawn bunny, hearts) and **Fyodor** (Bungo Stray Dogs: frozen navy, frost
white, blood red and gold trim; an ice header with his star floor, red crystals, a glowing apple, a
rat and white cape fur; the title in Russian, "Преступление и наказание"; apple knobs; faint snow).
**Ulquiorra** (Bleach: black, bone white and green; a Hueco Mundo header with a crescent moon, white
dunes, dead quartz trees and bats for "Murciélago"; his broken hollow mask with green tear lines as the
logo; hollow-hole knobs; drifting white sand).
Themes are one table (`THEMES` in ui.cpp): colours, corner radii, logo, subtitle, optional gradient
Play button, window border and card outlines.

**Background art**: any picture per theme (`Choose image...`), copied to `art/<theme>.<ext>` next to
the client (`client_art_<theme>`), drawn faded behind the panels. A picture on a flat background with
no transparency gets that background removed (flood fill from the edges). OldFeel ships no artwork:
official character art can't be redistributed, so players add their own.

## Low latency mode (`low_latency`, Game tab)
At most one frame in flight: the swap chain is made with FRAME_LATENCY_WAITABLE_OBJECT (unless the
game asks for it itself), SetMaximumFrameLatency(1), and OldFeel waits on the object after each
Present; D3D11 games injected later get IDXGIDevice1::SetMaximumFrameLatency instead. Checked with the
test app on D3D11 and D3D12, VSync on and off, including a ResizeBuffers mid-run.

## Performance switches (PC tab, v1.2; src/perf.cpp, client/winperf.cpp)
None of these touch the game's own settings.
- **Priority boost** (`perf_boost`, live): high CPU priority, power throttling off (EcoQoS off, so
  Windows keeps the game on the fast cores), high GPU scheduling priority, 1 ms timer resolution.
- **Best performance power mode** (`perf_power`): the DLL sets the Windows power mode overlay to Best
  performance and leaves the previous one in `power_restore.txt`; the client puts it back once the
  game is gone (also after a crash). The power plan itself is never changed.
- **Turn off Game Bar capture**: HKCU GameDVR_Enabled / AppCaptureEnabled / HistoricalCaptureEnabled
  set to 0; the previous values are kept in config.ini and restored when unticked.
- Startup tip when Windows Game Mode is off.

Checked 2026-12-18 with the test app: priority High, power overlay switched and restored by the
client. Game Bar switch not tried on a real profile.

## FPS cap, resolution, watcher, PC check (Game and PC tabs)

In the game (DLL, works with the client closed):

- **FPS cap** (`fps_cap`, live, src/framelimit.cpp): `auto` = refresh rate - 3, `screen` = refresh rate, or
  a number. Waits after each Present on a high-resolution timer, then spins the last 0.5 ms.
- **30 FPS when tabbed out** (`bg_limit`, live): from one second after another window comes to the front,
  but never while the game is still starting (it must have been in front for two seconds first).
- **Resolution** (`play_resolution`, live, src/display.cpp): switches the game's screen while the game runs,
  with Windows' temporary mode (never saved to the display settings). Undone when the game window closes; the
  client also checks, using `resolution_restore.txt`, in case the game crashed.
- **Watch for lag causes** (`pc_watch`, live, src/pcwatch.cpp): every 5 s, network cards over 1.5 MB/s that
  isn't the game's own traffic (15 s in a row), and CPU speed at least 18% below minutes 1-4 of the session
  under a similar load. A drop like that is usually heat or a laptop's power limit, but temperature itself
  isn't read. Shows one line in the game's corner and writes `pc_watch.txt` for the client.

In the client (`client/pccheck.cpp`, only looks, changes nothing), **Check now**:

- active packs with 128x+ block textures or 2048 px+ sky images (encrypted Marketplace packs can't be read)
- overlay and recording programs whose DLLs are inside the running game
- mouse polling rate, measured while the mouse moves over the client: warns from 2000 Hz up, or at 250 Hz and below
- what the watcher noted last session

`test/pcperf_test.cpp` checks the rules with made-up readings and packs. Checked 2026-12-27 with the test
app: caps on D3D11 and D3D12, the tabbed-out limit, the warning line. The resolution switch ran only as a dry run
(`OLDFEEL_DISPLAY_DRYRUN=1`). None of it has been tried in Minecraft yet.

## All 1.16 / 1.18 visuals in one pack
- With hand bob, item swing, first person, look and sky all ticked, Apply visuals switches on one combined pack instead of
  five: `all_visuals`, or `all_visuals_javaanims` when the hand bob is set to Java 1.7 Animations. The stronger hurt colour
  stays its own pack. Untick any of the five and the single packs are used again.
- The Java version only has the matching hand bob; the Java 1.7 Animations pack itself (by ambient) isn't included.
- `tools/make_client_packs.py` makes both. In `client_packs/` they hold only the merged animations; the client adds the look
  and sky files on install (`oldfeel_parts.txt`). `OldFeel_All_in_one.mcpack` and `..._JavaAnims.mcpack` are complete.
- `breathing_bob` is in both swing and first person; swing's wins, as it did with separate packs.
- The 1.18 look sits above the player's own packs, so its textures (potions, doors, beds, signs...) replace theirs. Since
  v1.3.0 it has no diamond, gold or diamond horse armour any more, so armour always comes from the player's pack.

## Low-end mode (PC tab; client/lowend.cpp) and Fewer effects (`light_effects`, Game tab, live; src/effects.cpp)
- **Low-end mode** reads the graphics cards, memory, processor, screen and charger, then sets `light_effects`, `perf_boost`,
  `perf_power`, `bg_limit` and `vsync_off`, and turns Game Bar capture off. With built-in graphics or under 3 GB of graphics
  memory it also picks a play resolution of 720 to 900 lines, only if the screen keeps its refresh rate there. With both a
  built-in and a separate graphics card it sets Windows' own Settings > Display > Graphics choice for Minecraft to the
  fast one (HKCU UserGpuPreferences, `GpuPreference=2`, other values in it kept). Minecraft's own settings are not touched.
- Switching it off puts back what it changed (`client_lowend_before` / `client_lowend_set`), except what was changed by hand since.
- **Fewer effects** leaves out particle batches past 16 per frame (a batch is one emitter, or all particles of one kind) and
  all rain and snow layers. The count restarts at the game's `BgfxFrameBuilder::endFrame`. It shares its hooks with the
  frame timer (src/zonehooks.cpp), which then counts only what is still drawn. Clouds and animated textures are untouched.
- Played for about 27 minutes on 2026-12-28 (a fast PC): 2 to 3 particle batches per frame on average, far below the 16.
  Not tried on a low-end PC yet.

## Wi-Fi tab (shared/steadywifi.cpp, shared/netcheck.cpp, src/netwatch.cpp, client/netreport.cpp)
- **Steady Wi-Fi** (`steady_wifi`, live): while the game runs on Wi-Fi, Windows' background search for networks is off, the
  driver is in its low-delay (media streaming) mode, and the power plan's Wi-Fi power saving is off. Windows only accepts the
  first two while connected, so they're set again after a reconnect. The old values are in `wifi_restore.txt`; the client puts
  them back once the game is gone. Side effect: a laptop carried around may stay on a far router longer.
- **Ping and packet loss** (`net_counter`, live): one ping a second to the router and to 1.1.1.1 (Cloudflare), only while it is
  on and the game is in front; loss is over the last 30. It is not the ping to the game's server. When it goes bad, a
  notice says whether it starts at home or past the router; "home" needs both to be bad, since routers often answer late.
- **Check my connection**: the same pings for 10 seconds, plus cable / Wi-Fi / VPN, signal and 2.4 GHz.
- None of it uses the Wi-Fi calls that need Windows' location permission.
- Steady Wi-Fi has not run on a connected Wi-Fi card yet (the development PC uses a cable).

## Frame timer (`frame_timer`, PC tab, live; src/frametimer.cpp)

Records where each frame's time goes while you play, to see what is worth optimising. Times 17 of the game's
functions and counts 5 kinds of draws (list: `src/frametimer_zones.h`), found by their profiler zone names in one
pass (`findZoneFunctions`, about a second). A function that isn't found, or was inlined into another, is left out
and named in the report. Also reads the graphics card load (Windows' GPU Engine counter). Only seconds in a world
with the game in front count.

Writes next to the DLL every 10 s: `frame_timer.txt` (what holds the FPS back, time per frame by part for all /
slowest / fastest seconds, stutters with their cause) and `frame_timer.csv` (one line per second). The recording
before is kept as `frame_timer_previous.*`. Nothing is sent anywhere. The hooks stay in place until the game closes
but do nothing while it's off.

`test/frametimer_test.cpp` checks the bookkeeping, the pass-through hooks and the summary; given the game's exe it also
checks that every function is found (1.26.71: all 22). Not yet run inside Minecraft.

## Behind-walls entity culling (work in progress, src/hooks/cull.cpp)
Hooks `DataDrivenRenderer::render(BaseActorRenderContext&, ActorRenderData&)` (the draw for nearly
all mobs and players), found through its profiler zone record (`src/profsig.cpp`, checked against
1.26.71 by `profsig_test`). ActorRenderData: +0x00 Actor*, +0x10 Vec3 draw position. Players are
recognised by a `minecraft:player` string in the renderer. Today it only measures (cull_entities=1
logs 30 s of draw counts); the occlusion test (block lookup or the game's chunk visibility) is not
built. Tools: `re/scripts/xref.py` (pointer / code / call references without Ghidra) and the
`str:` / `callers:` options of `re/scripts/DumpCameraLite.java`.

## FPS counter and VSync off (client checkboxes, src/overlay.cpp, src/hooks/vsync.cpp)
At start the DLL makes a throwaway D3D11 flip swap chain to reach dxgi's Present / ResizeBuffers
(dxgi runs the same code for D3D11 and D3D12 swap chains: checked, identical addresses) and hooks
them, plus the factory's CreateSwapChain* calls. Works on both APIs and with Inject as well as Play.

- **FPS counter** (`fps_counter`, live): every Present is timestamped with the high-resolution
  timer. A small click-through window over the game's bottom-left corner shows FPS (frames in the last
  second / their time, updated twice a second), the average frame time and the 1% low (99th
  percentile frame time over 5 s). It is shown only while the game is the front window and never
  touches the game's rendering. `OLDFEEL_FPS_TEST=<png>` (testing): shown without focus, each
  drawing saved to that file.
- **VSync off** (`vsync_off`): the game's own VSync off still stays at the refresh rate on the GDK
  build. OldFeel allows tearing when the swap chain is created (only possible at that moment, so start
  the game with Play) and presents with interval 0 + DXGI_PRESENT_ALLOW_TEARING; off is live.

Checked 2026-12-18 with a test app that loads OldFeel.dll and presents with VSync on a 240 Hz
screen: 240 FPS normally; with vsync_off D3D11 6,202 FPS (OldFeel's count 5,999) and D3D12 5,254
(5,217). Counter drawings checked. Not yet checked in Minecraft itself.
