#pragma once
#include <windows.h>
#include <string>

// Settings from config.ini (next to the DLL). Defaults = the tuned setup; config.ini overrides.
struct Config {
    bool  hurtcam = true;             // OldFeel draws the hurt tilt (0 = leave the game's own)
    float hurtcamStrength = 0.5f;     // 1.0 = the classic 14 degrees (1.16 / 1.18)
    float hurtcamDurationMs = 500.0f; // classic = 500 (10 ticks)
    int   hurtcamDirMode = 4;         // 0 same side, 1 random left/right, 2 toward attacker, 3 fixed angle, 4 attacker side + dip
    float hurtcamDirDeg = -20.0f;     // mode 3: 0 lean left, 180 lean right, -90 dip, between = mix
    float hurtcamDipDeg = 75.0f;      // mode 4: share of the tilt that dips (0 = pure roll, 90 = pure dip)
    bool  hurtcamDirFlip = false;     // modes 2/4: mirror left <-> right
    bool  hurtcamPitchFlip = false;   // mode 2: mirror front <-> back (1 = front hits dip down)
    int   hurtcamPaths = 3;           // 1 = screen (camera rotation), 2 = hand/sword (matrix), 3 = both
    bool  diag = false;               // log hits and the game's tilt per frame to OldFeel.log
    bool  diagDump = false;           // log raw camera-object floats 4x per second
    bool  shaders = false;            // swap in the shader set below (needs a game restart)
    std::string shadersSet = "estn";  // folder under shaders\ next to the DLL
    bool  skyShader = false;          // sky fix shader (shaders\sky): pack sky height + four-sky sheets
    bool  perfBoost = false;          // high CPU/GPU priority, no power throttling, 1 ms timer (live)
    bool  perfPower = false;          // Best performance power mode while the game runs (live)
    bool  cullEntities = false;       // work in progress: hooks the entity draw and only measures (game start)
    bool  fpsCounter = false;         // FPS counter in the game window's corner (live)
    bool  lowLatency = false;         // one frame in flight (waitable swap chain needs Play; D3D11 fallback live)
    int   fpsCap = 0;                 // 0 off, -1 just under the refresh rate, -2 the refresh rate, else FPS (live)
    bool  bgLimit = false;            // 30 FPS while another window is in front (live)
    bool  steadyWifi = false;         // no background Wi-Fi search or power saving while the game runs (live)
    bool  netCounter = false;         // router and internet ping, packet loss under the FPS counter (live)
    bool  lightEffects = false;       // fewer particles, no rain or snow (live)
    int   playResW = 0, playResH = 0; // screen resolution while the game runs, 0 = leave it (live)
    bool  frameTimer = false;         // record where frame time goes (live)
    bool  pcWatch = false;            // warn about downloads and a CPU that slows down (live)
    bool  vsyncOff = false;           // present without vsync, tearing allowed (uncaps FPS); live, but tearing needs Play
};

extern Config g_cfg;

// Reads config.ini next to the DLL; missing keys keep their defaults.
void loadConfig(HMODULE self);

// Re-reads config.ini if it changed (checked at most every 2 s); called from a frame hook.
void maybeReloadConfig();
