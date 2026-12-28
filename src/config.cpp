#include "config.h"
#include "log.h"
#include <fstream>
#include <string>

Config g_cfg;

static std::wstring g_path;
static FILETIME g_lastWrite{};

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r");
    size_t b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

static bool fileTime(FILETIME& out) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(g_path.c_str(), GetFileExInfoStandard, &a)) return false;
    out = a.ftLastWriteTime;
    return true;
}

static void readFile() {
    std::ifstream f(g_path);
    if (!f) { logf("config.ini not found, using defaults"); return; }
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = trim(line.substr(0, eq));
        std::string v = trim(line.substr(eq + 1));
        try {
            if      (k == "hurtcam")             g_cfg.hurtcam = v == "1";
            else if (k == "hurtcam_strength")    g_cfg.hurtcamStrength = std::stof(v);
            else if (k == "hurtcam_duration_ms") g_cfg.hurtcamDurationMs = std::stof(v);
            else if (k == "hurtcam_dir_mode")    g_cfg.hurtcamDirMode = std::stoi(v);
            else if (k == "hurtcam_dir_deg")     g_cfg.hurtcamDirDeg = std::stof(v);
            else if (k == "hurtcam_dip_deg")     g_cfg.hurtcamDipDeg = std::stof(v);
            else if (k == "hurtcam_dir_flip")    g_cfg.hurtcamDirFlip = v == "1";
            else if (k == "hurtcam_pitch_flip")  g_cfg.hurtcamPitchFlip = v == "1";
            else if (k == "hurtcam_paths")       g_cfg.hurtcamPaths = std::stoi(v);
            else if (k == "diag")                g_cfg.diag = v == "1";
            else if (k == "diag_dump")           g_cfg.diagDump = v == "1";
            else if (k == "shaders")             g_cfg.shaders = v == "1";
            else if (k == "shaders_set")         g_cfg.shadersSet = v;
            else if (k == "sky_shader")          g_cfg.skyShader = v == "1";
            else if (k == "vsync_off")           g_cfg.vsyncOff = v == "1";
            else if (k == "low_latency")         g_cfg.lowLatency = v == "1";
            else if (k == "fps_counter")         g_cfg.fpsCounter = v == "1";
            else if (k == "fps_cap")             g_cfg.fpsCap = v == "auto" ? -1 : v == "screen" ? -2 : std::stoi(v);
            else if (k == "bg_limit")            g_cfg.bgLimit = v == "1";
            else if (k == "steady_wifi")         g_cfg.steadyWifi = v == "1";
            else if (k == "net_counter")         g_cfg.netCounter = v == "1";
            else if (k == "light_effects")       g_cfg.lightEffects = v == "1";
            else if (k == "play_resolution") {
                size_t x = v.find('x');
                bool set = x != std::string::npos;
                g_cfg.playResW = set ? std::stoi(v.substr(0, x)) : 0;
                g_cfg.playResH = set ? std::stoi(v.substr(x + 1)) : 0;
            }
            else if (k == "frame_timer")         g_cfg.frameTimer = v == "1";
            else if (k == "pc_watch")            g_cfg.pcWatch = v == "1";
            else if (k == "perf_boost")          g_cfg.perfBoost = v == "1";
            else if (k == "perf_power")          g_cfg.perfPower = v == "1";
            else if (k == "cull_entities")       g_cfg.cullEntities = v == "1";
            else if (k.rfind("client_", 0) == 0) {}   // the client app's own settings
            else logf("config: unknown key %s", k.c_str());
        } catch (...) {
            logf("config: bad value for %s", k.c_str());
        }
    }
    logf("config: hurtcam=%d strength=%.2f duration=%.0fms dir_mode=%d dir_deg=%.0f dip_deg=%.0f flip=%d paths=%d diag=%d",
         g_cfg.hurtcam, g_cfg.hurtcamStrength, g_cfg.hurtcamDurationMs, g_cfg.hurtcamDirMode, g_cfg.hurtcamDirDeg,
         g_cfg.hurtcamDipDeg, g_cfg.hurtcamDirFlip, g_cfg.hurtcamPaths, g_cfg.diag);
}

void loadConfig(HMODULE self) {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(self, path, MAX_PATH);
    g_path = path;
    g_path = g_path.substr(0, g_path.find_last_of(L"\\/") + 1) + L"config.ini";
    fileTime(g_lastWrite);
    readFile();
}

void maybeReloadConfig() {
    static ULONGLONG lastCheck = 0;
    ULONGLONG now = GetTickCount64();
    if (g_path.empty() || now - lastCheck < 2000) return;
    lastCheck = now;
    FILETIME t;
    if (!fileTime(t) || CompareFileTime(&t, &g_lastWrite) == 0) return;
    g_lastWrite = t;
    logf("config.ini changed, reloading");
    readFile();
}
