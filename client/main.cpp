// OldFeel client: one window for the 1.16 / 1.18 visuals (installed and switched on as packs behind
// the scenes), the hurt camera settings (config.ini, applied live by the DLL) and Play / Inject.

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <commdlg.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include "ini.h"
#include "packs.h"
#include "embedded.h"
#include "estn.h"
#include "storeupdates.h"
#include "embedded_ids.h"
#include "ui.h"
#include "winperf.h"
#include "pccheck.h"
#include "lowend.h"
#include "netreport.h"
#include "../shared/inject.h"

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace fs = std::filesystem;

static const wchar_t* GAME_EXE = L"Minecraft.Windows.exe";

enum Id {
    ID_HANDBOB = 100, ID_HB_NORMAL, ID_HB_JAVA, ID_SWING, ID_LOOK, ID_HURTCOL, ID_FP118, ID_SKY118, ID_SKYFIX, ID_SKYSHIFT, ID_PROFILE, ID_APPLY,
    ID_HC_ON = 200, ID_SHADERS, ID_STRENGTH, ID_DURATION, ID_MODE, ID_DIP, ID_ANGLE, ID_FRONTDIP, ID_FLIP, ID_PATHS, ID_VSYNC, ID_FPS, ID_BOOST, ID_POWER, ID_CULL, ID_LATENCY, ID_THEME, ID_ART, ID_ART_PICK, ID_ART_CLEAR,
    ID_FPSCAP, ID_BGLIMIT, ID_PLAYRES, ID_WATCH, ID_CHECK, ID_CHECK_NOW, ID_FRAMETIMER, ID_LOWEND, ID_EFFECTS, ID_WIFI, ID_NETLINE, ID_NET, ID_NET_NOW,
    ID_PLAY = 300, ID_INJECT, ID_STATUS, ID_NOUPDATE, ID_GAMEBAR,
    TIMER_STATUS = 1, TIMER_WAITGAME = 2,
};

struct App {
    HWND wnd{};
    fs::path dir, packsDir, dll;
    Ini* ini{};
    std::vector<ClientPack> packs;
    std::vector<Profile> profiles;
    std::vector<ScreenSize> sizes;   // play resolutions offered, in dropdown order
    PollingMeter mouse;
    int waitTicks = 0;
    bool loading = false;
} g;

static const wchar_t* VERSION = L"v1.5";

// ---------------- helpers ----------------

static std::string narrow(const std::wstring& s) {   // profile ids are plain ASCII (digits / "Shared")
    std::string o;
    for (wchar_t ch : s) o += static_cast<char>(ch);
    return o;
}

// The hand bob style is one two-way switch (ID_HB_JAVA: 0 normal, 1 Java 1.7 Animations).
static bool checked(int id) { return id == ID_HB_JAVA ? ui::sel(ID_HB_JAVA) == 1 : ui::checked(id); }
static void check(int id, bool on) {
    if (id == ID_HB_JAVA) ui::setSel(ID_HB_JAVA, on ? 1 : 0);
    else if (id != ID_HB_NORMAL) ui::check(id, on);
}
static int slider(int id) { return ui::value(id); }
static int comboSel(int id) { return ui::sel(id); }
static void setStatus(const std::wstring& s) { ui::setStatus(s); }

// ---------------- hurt camera <-> config.ini ----------------

struct FpsCap { const char* value; const wchar_t* text; };   // fps_cap in config.ini
static const FpsCap FPS_CAPS[] = {
    { "0", L"No cap" }, { "auto", L"Just under my screen (G-Sync, FreeSync)" }, { "screen", L"Same as my screen" },
    { "60", L"60 FPS" }, { "120", L"120 FPS" }, { "144", L"144 FPS" }, { "165", L"165 FPS" }, { "240", L"240 FPS" }, { "300", L"300 FPS" },
};

static const int PATHS_VALUE[] = { 3, 1, 2 };   // combo index -> hurtcam_paths

static void refreshLabels() {
    wchar_t buf[64];
    swprintf(buf, 64, L"%d%% (%.1fÂ°)", slider(ID_STRENGTH), 14.0 * slider(ID_STRENGTH) / 100.0); ui::setValueText(ID_STRENGTH, buf);
    swprintf(buf, 64, L"%d ms", slider(ID_DURATION)); ui::setValueText(ID_DURATION, buf);
    swprintf(buf, 64, L"%dÂ°", slider(ID_DIP)); ui::setValueText(ID_DIP, buf);
    swprintf(buf, 64, L"%dÂ°", slider(ID_ANGLE)); ui::setValueText(ID_ANGLE, buf);
    swprintf(buf, 64, L"%+.2f", slider(ID_SKYSHIFT) / 100.0); ui::setValueText(ID_SKYSHIFT, buf);
    ui::enable(ID_SKYSHIFT, checked(ID_SKYFIX));
    int mode = comboSel(ID_MODE);
    ui::enable(ID_DIP, mode == 4);
    ui::enable(ID_ANGLE, mode == 3);
    ui::enable(ID_FRONTDIP, mode == 2);
    ui::enable(ID_FLIP, mode == 2 || mode == 4);
    ui::enable(ID_HB_JAVA, checked(ID_HANDBOB));
}

static void saveHurtcam() {
    if (g.loading) return;
    g.ini->load();   // pick up edits made by hand in the meantime
    g.ini->set("hurtcam", checked(ID_HC_ON) ? "1" : "0");
    g.ini->set("shaders", checked(ID_SHADERS) ? "1" : "0");
    g.ini->set("vsync_off", checked(ID_VSYNC) ? "1" : "0");
    g.ini->set("low_latency", checked(ID_LATENCY) ? "1" : "0");
    g.ini->set("fps_counter", checked(ID_FPS) ? "1" : "0");
    g.ini->set("fps_cap", FPS_CAPS[comboSel(ID_FPSCAP)].value);
    g.ini->set("bg_limit", checked(ID_BGLIMIT) ? "1" : "0");
    g.ini->set("light_effects", checked(ID_EFFECTS) ? "1" : "0");
    g.ini->set("steady_wifi", checked(ID_WIFI) ? "1" : "0");
    g.ini->set("net_counter", checked(ID_NETLINE) ? "1" : "0");
    int size = comboSel(ID_PLAYRES);
    g.ini->set("play_resolution", size > 0 && size <= (int)g.sizes.size()
        ? std::to_string(g.sizes[size - 1].w) + "x" + std::to_string(g.sizes[size - 1].h) : std::string("0"));
    g.ini->set("pc_watch", checked(ID_WATCH) ? "1" : "0");
    g.ini->set("frame_timer", checked(ID_FRAMETIMER) ? "1" : "0");
    g.ini->set("perf_boost", checked(ID_BOOST) ? "1" : "0");
    g.ini->set("perf_power", checked(ID_POWER) ? "1" : "0");
    g.ini->setNum("hurtcam_strength", slider(ID_STRENGTH) / 100.0);
    g.ini->setNum("hurtcam_duration_ms", slider(ID_DURATION), 0);
    g.ini->setNum("hurtcam_dir_mode", comboSel(ID_MODE), 0);
    g.ini->setNum("hurtcam_dip_deg", slider(ID_DIP), 0);
    g.ini->setNum("hurtcam_dir_deg", slider(ID_ANGLE), 0);
    g.ini->set("hurtcam_pitch_flip", checked(ID_FRONTDIP) ? "1" : "0");
    g.ini->set("hurtcam_dir_flip", checked(ID_FLIP) ? "1" : "0");
    g.ini->setNum("hurtcam_paths", PATHS_VALUE[comboSel(ID_PATHS)], 0);
    g.ini->save();
}

static void saveVisualChoices() {
    if (g.loading) return;
    g.ini->load();
    g.ini->set("client_handbob", checked(ID_HANDBOB) ? "1" : "0");
    g.ini->set("client_handbob_java", checked(ID_HB_JAVA) ? "1" : "0");
    g.ini->set("client_swing", checked(ID_SWING) ? "1" : "0");
    g.ini->set("client_look118", checked(ID_LOOK) ? "1" : "0");
    g.ini->set("client_hurtcolour", checked(ID_HURTCOL) ? "1" : "0");
    g.ini->set("client_fp118", checked(ID_FP118) ? "1" : "0");
    g.ini->set("client_sky118", checked(ID_SKY118) ? "1" : "0");
    g.ini->set("client_skyfix", checked(ID_SKYFIX) ? "1" : "0");
    g.ini->setNum("client_sky_shift", slider(ID_SKYSHIFT) / 100.0);
    int p = comboSel(ID_PROFILE);
    if (p >= 0 && p < (int)g.profiles.size()) g.ini->set("client_profile", narrow(g.profiles[p].id));
    g.ini->save();
}

// ---------------- actions ----------------

static const ClientPack* pack(const char* folder) {
    for (const auto& p : g.packs) if (p.folder == folder) return &p;
    return nullptr;
}

static bool prepareSkyShaderNow(std::wstring& status);

static void applyVisuals() {
    if (findProcess(GAME_EXE)) {
        MessageBoxW(g.wnd, L"Close Minecraft first: the game reads (and rewrites) its pack list while it runs.", L"OldFeel", MB_ICONINFORMATION);
        return;
    }
    int p = comboSel(ID_PROFILE);
    if (p < 0 || p >= (int)g.profiles.size()) { setStatus(L"No Minecraft profile found."); return; }
    // top to bottom = highest priority first
    std::vector<ClientPack> on;
    auto want = [&](bool yes, const char* folder) { if (yes) if (const ClientPack* cp = pack(folder)) on.push_back(*cp); };
    want(checked(ID_HURTCOL), "hurt_colour");
    want(checked(ID_SWING), "swing");              // above first person: its no-idle-bob wins when both are on
    want(checked(ID_FP118), "firstperson_118");
    want(checked(ID_LOOK), "look_118");
    want(checked(ID_SKY118), "sky_118");
    want(checked(ID_HANDBOB), checked(ID_HB_JAVA) ? "hand_bob_javaanims" : "hand_bob");
    const size_t chosen = on.size();
    on = combinePacks(g.packs, on);                // all five 1.16 / 1.18 visuals on: one pack instead of five
    const bool combined = on.size() < chosen;
    std::wstring skyNote;
    bool skyShader = false;
    if (checked(ID_SKYFIX)) {
        // preferred: the sky shader (exact height, and day / sunset / night for four-sky packs);
        // if this game version can't take it, re-draw the pack's images instead
        std::wstring st;
        skyShader = prepareSkyShaderNow(st);
        if (skyShader) skyNote = L" Pack skies fixed by the sky shader (height, and day / sunset / night for four-sky packs like Luz).";
        else {
            setStatus(L"Re-drawing the pack sky...");
            SkyFixResult sr = buildSkyFix(g.profiles[p], slider(ID_SKYSHIFT) / 100.0);
            if (!sr.error.empty()) { setStatus(sr.error); return; }
            if (sr.made) { on.insert(on.begin(), sr.pack); skyNote = L" Sky re-drawn from: " + sr.sourceName + (sr.sheet ? L" (four-sky sheet: day sky only)." : L"."); }
            else skyNote = L" No active pack has a custom sky, so there was nothing to fix.";
        }
    }
    g.ini->load();
    g.ini->set("sky_shader", skyShader ? "1" : "0");
    g.ini->save();
    int imported = 0;
    std::wstring err = applyPacks(g.packsDir, g.packs, on, g.profiles[p], &imported);
    saveVisualChoices();
    std::wstring imp = imported ? L" Imported " + std::to_wstring(imported) + L" missing pack(s)." : L"";
    setStatus(err.empty() ? L"Visuals applied (" + std::to_wstring(on.size()) + (combined ? L" pack(s) on; the 1.16 / 1.18 visuals are one pack)." : L" pack(s) on).") + imp + skyNote : err);
}

// Remembers where the game is installed whenever it is seen running (for the ESTN patching).
static void rememberGameDir() {
    fs::path c = runningGameContent();
    if (c.empty()) return;
    g.ini->load();
    if (g.ini->get("client_game_dir", "") != c.string()) { g.ini->set("client_game_dir", c.string()); g.ini->save(); }
}

// Splices the client's ESTN kit into this player's own game shader files (shaders\estn next to the DLL).
static bool prepareEstnNow() {
    rememberGameDir();
    g.ini->load();
    fs::path content = findGameContent(fs::path(g.ini->get("client_game_dir", "")));
    if (content.empty()) {
        setStatus(L"ESTN: couldn't find Minecraft. Start it once with Play so the client learns where it is.");
        return false;
    }
    g.ini->set("client_game_dir", content.string());
    g.ini->save();
    int ready = 0, total = 0;
    setStatus(prepareEstn(content, g.dir / L"shaders" / L"estn", ready, total));
    return ready > 0;
}

// Makes shaders\sky from the client's sky kit and the player's own game files; true when it's usable.
static bool prepareSkyShaderNow(std::wstring& status) {
    if (!skyKitPresent()) { status = L"no sky shader in this client"; return false; }
    rememberGameDir();
    g.ini->load();
    fs::path content = findGameContent(fs::path(g.ini->get("client_game_dir", "")));
    if (content.empty()) { status = L"Minecraft not found"; return false; }
    int ready = 0, total = 0;
    status = prepareKit(IDR_SKY_KIT, L"Sky shader", content, g.dir / L"shaders" / L"sky", ready, total);
    return total > 0 && ready == total;
}

static void tryInject() {
    DWORD pid = findProcess(GAME_EXE);
    if (!pid) { setStatus(L"Minecraft isn't running."); return; }
    rememberGameDir();
    if (isModuleLoaded(pid, L"OldFeel.dll")) { setStatus(L"OldFeel is already active in the game."); return; }
    std::wstring err = injectDll(pid, g.dll.wstring());
    setStatus(err.empty() ? L"OldFeel hurt camera active." : L"Inject failed: " + err);
}

static void play() {
    if (findProcess(GAME_EXE)) { tryInject(); return; }
    if (checked(ID_SHADERS)) prepareEstnNow();   // catches game updates before the game loads its shaders
    if (checked(ID_SKYFIX)) {                     // same for the sky shader; Apply visuals picks the fallback if it fails
        std::wstring st;
        bool ok = prepareSkyShaderNow(st);
        g.ini->load();
        if (g.ini->get("sky_shader", "0") == "1" && !ok) { g.ini->set("sky_shader", "0"); g.ini->save(); }
    }
    ShellExecuteW(nullptr, L"open", L"minecraft:", nullptr, nullptr, SW_SHOWNORMAL);
    g.waitTicks = 0;
    SetTimer(g.wnd, TIMER_WAITGAME, 100, nullptr);
    setStatus(L"Starting Minecraft... (start it yourself if nothing happens)");
}

static void updateStatusLine() {
    if (g.waitTicks) return;   // the wait timer is talking
    DWORD pid = findProcess(GAME_EXE);
    restoreScreenIfGameGone(g.dir, pid != 0);
    restoreWifiIfGameGone(g.dir, pid != 0);                            // steady_wifi: Windows' Wi-Fi settings again
    restorePowerModeIfGameGone(g.dir, pid != 0);                       // perf_power: the user's own mode again
    bool active = pid && isModuleLoaded(pid, L"OldFeel.dll");
    std::wstring s = pid ? (active ? L"Game running, OldFeel active." : L"Game running, OldFeel not injected yet.")
                         : L"Game not running.";
    const std::wstring& cur = ui::status();
    if (cur.rfind(L"Game ", 0) == 0 || cur.empty())                   // don't overwrite action results
        ui::setStatus(s, !pid ? ui::Dot::Grey : active ? ui::Dot::Green : ui::Dot::Amber);
}

// ---------------- window ----------------

static void build() {
    using ui::tab;
    ui::tabs({ L"Visuals", L"Sky and shaders", L"Hurt cam", L"Game", L"PC", L"Wi-Fi", L"Themes" });

    ui::toggle(ID_HANDBOB, tab(0), L"1.16 hand bob", L"The 1.16.20 walking bob, also with View Bobbing on");
    ui::segment(ID_HB_JAVA, tab(0), { L"Normal", L"For Java 1.7 Animations pack" });
    ui::toggle(ID_SWING, tab(0), L"1.16 item swing", L"No idle breathing bob");
    ui::toggle(ID_FP118, tab(0), L"1.18 first person", L"Shield, bow, crossbow, throwing, item-swap dip");
    ui::toggle(ID_LOOK, tab(0), L"1.18 look", L"Textures, particles, third-person animations");
    ui::toggle(ID_SKY118, tab(0), L"1.18 sky", L"Clouds, fog and sky tint");
    ui::toggle(ID_HURTCOL, tab(0), L"Stronger hurt colour", L"Redder flash on players you hit");

    ui::toggle(ID_SKYFIX, tab(1), L"Fix custom skies", L"Pack skies drawn too high, stretched or tiled");
    ui::slider(ID_SKYSHIFT, tab(1), L"Sky shift", -50, 50, 20, true);
    ui::toggle(ID_SHADERS, tab(1), L"ESTN shaders", L"Waving plants, water, sun beams; next game start");
    if (!estnKitPresent()) { ui::setLabel(ID_SHADERS, L"ESTN shaders (not in this client)"); ui::enable(ID_SHADERS, false); }

    std::vector<std::wstring> names;
    int other = 1;                                                    // account ids mean nothing to people
    for (size_t k = 0; k < g.profiles.size(); k++)
        names.push_back(k == 0 ? L"Last used profile" : g.profiles[k].id == L"Shared" ? L"Shared"
                                                      : L"Other profile " + std::to_wstring(++other));
    ui::dropdown(ID_PROFILE, tab(0) | tab(1), L"Profile", names, 0, ID_APPLY, L"Apply visuals");

    ui::toggle(ID_HC_ON, tab(2), L"OldFeel hurt camera", L"Changes here apply live, also in game");
    ui::slider(ID_STRENGTH, tab(2), L"Strength", 0, 150, 50);
    ui::slider(ID_DURATION, tab(2), L"Length", 200, 1000, 500);
    ui::dropdown(ID_MODE, tab(2), L"Direction", { L"Same side every hit", L"Random left/right", L"Toward the attacker",
                                                  L"Fixed angle", L"Attacker side + dip" }, 4);
    ui::slider(ID_DIP, tab(2), L"Dip (side + dip)", 0, 90, 75);
    ui::slider(ID_ANGLE, tab(2), L"Angle (fixed)", -180, 180, -20);
    ui::toggle(ID_FRONTDIP, tab(2), L"Front hits dip down");
    ui::toggle(ID_FLIP, tab(2), L"Swap left and right");
    ui::dropdown(ID_PATHS, tab(2), L"Draw on", { L"Screen + hand (like the game)", L"Screen only", L"Hand only" }, 0);

    ui::toggle(ID_FPS, tab(3), L"FPS counter", L"FPS, frame time and 1% low in the game's corner");
    ui::toggle(ID_VSYNC, tab(3), L"VSync off", L"Uncaps FPS; start the game with Play");
    ui::toggle(ID_LATENCY, tab(3), L"Low latency mode", L"One frame queued: clicks show sooner; start with Play");
    std::vector<std::wstring> caps;
    for (const auto& c : FPS_CAPS) caps.push_back(c.text);
    ui::dropdown(ID_FPSCAP, tab(3), L"FPS cap", caps, 0);
    ui::toggle(ID_BGLIMIT, tab(3), L"30 FPS when tabbed out", L"Frees the PC while another window is in front");

    ui::toggle(ID_LOWEND, tab(4), L"Low-end mode", L"Checks this PC and turns on what helps it");
    ui::toggle(ID_BOOST, tab(4), L"Priority boost", L"CPU and GPU priority, fast cores, 1 ms timer");
    ui::toggle(ID_POWER, tab(4), L"Best performance power mode", L"Only while Minecraft runs; put back after");
    g.sizes = smallerScreenSizes();
    std::string res = g.ini->get("play_resolution", "0");
    int rw = 0, rh = 0;
    if (sscanf_s(res.c_str(), "%dx%d", &rw, &rh) == 2 &&      // keep a choice made on another screen
        std::none_of(g.sizes.begin(), g.sizes.end(), [&](const ScreenSize& s) { return s.w == rw && s.h == rh; })) g.sizes.push_back({ rw, rh });
    std::vector<std::wstring> sizes{ L"Leave my screen alone" };
    int cur = 0;
    for (const auto& s : g.sizes) {
        if (s.w == rw && s.h == rh) cur = (int)sizes.size();
        sizes.push_back(std::to_wstring(s.w) + L" x " + std::to_wstring(s.h) + (s.hz ? L" at " + std::to_wstring(s.hz) + L" Hz" : std::wstring()));
    }
    ui::dropdown(ID_PLAYRES, tab(4), L"Resolution", sizes, cur);
    ui::toggle(ID_WATCH, tab(4), L"Watch for lag causes", L"Warns in game about downloads and overheating");
    ui::toggle(ID_FRAMETIMER, tab(4), L"Frame timer", L"Records what takes the time in each frame");
    ui::buttonRow(ID_CHECK, tab(4), L"Check my PC", ID_CHECK_NOW, L"Check now", 0, L"");
    ui::setValueText(ID_CHECK, L"Texture packs, overlays, mouse and the watcher");

    ui::toggle(ID_EFFECTS, tab(3), L"Fewer effects", L"Fewer particles, no rain or snow; for busy fights");
    ui::toggle(ID_GAMEBAR, tab(3), L"Turn off Game Bar capture", L"Background recording costs FPS; untick to undo");
    ui::toggle(ID_NOUPDATE, tab(3), L"Stop Microsoft Store auto-updates", L"Keeps Minecraft on this version; asks for admin");

    ui::toggle(ID_WIFI, tab(5), L"Steady Wi-Fi", L"No network searching or power saving while you play");
    ui::toggle(ID_NETLINE, tab(5), L"Ping and packet loss", L"Your router and the internet, in the game's corner");
    ui::buttonRow(ID_NET, tab(5), L"Check my connection", ID_NET_NOW, L"Check now", 0, L"");
    ui::setValueText(ID_NET, L"Is it the Wi-Fi or the provider? 10 seconds");

    ui::caption(tab(6), L"Pick a look; it changes straight away and is remembered.");
    ui::themePicker(ID_THEME, tab(6));
    ui::buttonRow(ID_ART, tab(6), L"Background art", ID_ART_PICK, L"Choose image...", ID_ART_CLEAR, L"Remove");

    ui::footer(ID_PLAY, L"Play", ID_INJECT, L"Inject");
}

static void loadState() {
    g.loading = true;
    Ini& i = *g.ini;
    check(ID_LOWEND, i.get("client_lowend", "0") == "1");
    check(ID_EFFECTS, i.get("light_effects", "0") == "1");
    check(ID_WIFI, i.get("steady_wifi", "0") == "1");
    check(ID_NETLINE, i.get("net_counter", "0") == "1");
    check(ID_HC_ON, i.get("hurtcam", "1") == "1");
    check(ID_SHADERS, i.get("shaders", "0") == "1");
    check(ID_VSYNC, i.get("vsync_off", "0") == "1");
    check(ID_LATENCY, i.get("low_latency", "0") == "1");
    check(ID_FPS, i.get("fps_counter", "0") == "1");
    std::string cap = i.get("fps_cap", "0");
    for (size_t k = 0; k < std::size(FPS_CAPS); k++) if (cap == FPS_CAPS[k].value) ui::setSel(ID_FPSCAP, (int)k);
    check(ID_BGLIMIT, i.get("bg_limit", "0") == "1");
    check(ID_WATCH, i.get("pc_watch", "0") == "1");
    check(ID_FRAMETIMER, i.get("frame_timer", "0") == "1");
    check(ID_BOOST, i.get("perf_boost", "0") == "1");
    check(ID_POWER, i.get("perf_power", "0") == "1");
    check(ID_GAMEBAR, gameBarCaptureOff());       // the real Windows state
    check(ID_NOUPDATE, storeAutoUpdatesBlocked());   // the real state, read from the registry
    ui::setValue(ID_STRENGTH, (int)(i.getNum("hurtcam_strength", 0.5) * 100 + 0.5));
    ui::setValue(ID_DURATION, (int)i.getNum("hurtcam_duration_ms", 500));
    ui::setSel(ID_MODE, (int)i.getNum("hurtcam_dir_mode", 4));
    ui::setValue(ID_DIP, (int)i.getNum("hurtcam_dip_deg", 75));
    ui::setValue(ID_ANGLE, (int)i.getNum("hurtcam_dir_deg", -20));
    check(ID_FRONTDIP, i.get("hurtcam_pitch_flip", "0") == "1");
    check(ID_FLIP, i.get("hurtcam_dir_flip", "0") == "1");
    int paths = (int)i.getNum("hurtcam_paths", 3);
    ui::setSel(ID_PATHS, paths == 1 ? 1 : paths == 2 ? 2 : 0);

    // visuals: saved choice, else what's actually switched on in the last-used profile
    std::string prof = i.get("client_profile", "");
    for (size_t k = 0; k < g.profiles.size(); k++)
        if (narrow(g.profiles[k].id) == prof) ui::setSel(ID_PROFILE, (int)k);
    bool haveChoices = !i.get("client_look118", "").empty();
    std::vector<std::string> active;
    if (!haveChoices && !g.profiles.empty()) active = activeClientPacks(g.packs, g.profiles[0]);
    auto on = [&](const char* key, const char* folder, bool def) {
        if (haveChoices) return i.get(key, def ? "1" : "0") == "1";
        for (const auto& a : active) if (a == folder) return true;
        return def;
    };
    check(ID_HANDBOB, on("client_handbob", "hand_bob", true) || on("client_handbob", "hand_bob_javaanims", false));
    bool java = i.get("client_handbob_java", "0") == "1";
    check(ID_HB_JAVA, java); check(ID_HB_NORMAL, !java);
    check(ID_SWING, on("client_swing", "swing", true));
    check(ID_LOOK, on("client_look118", "look_118", true));
    check(ID_HURTCOL, on("client_hurtcolour", "hurt_colour", false));
    check(ID_FP118, on("client_fp118", "firstperson_118", true));
    check(ID_SKY118, on("client_sky118", "sky_118", true));
    check(ID_SKYFIX, i.get("client_skyfix", "0") == "1");
    ui::setValue(ID_SKYSHIFT, (int)std::lround(i.getNum("client_sky_shift", 0.20) * 100));
    g.loading = false;
    refreshLabels();
}

// ---------------- background art (per theme, picked by the player; OldFeel ships none) ----------------

static std::string artKey() { return "client_art_" + narrow(ui::themeId(ui::sel(ID_THEME))); }

static void loadArtForTheme() {
    g.ini->load();
    std::string rel = g.ini->get(artKey(), "");
    fs::path p = rel.empty() ? fs::path() : g.dir / fs::path(rel);
    std::error_code ec;
    if (rel.empty() || !fs::exists(p, ec)) {
        ui::setArt(L"");
        ui::setValueText(ID_ART, L"None: pick any picture to show behind this theme");
        return;
    }
    bool ok = ui::setArt(p.wstring());
    ui::setValueText(ID_ART, ok ? p.filename().wstring() : L"Couldn't read " + p.filename().wstring());
}

static void pickArt() {
    wchar_t file[MAX_PATH] = L"";
    OPENFILENAMEW ofn{ sizeof(ofn) };
    ofn.hwndOwner = g.wnd;
    ofn.lpstrFilter = L"Pictures (*.png;*.jpg;*.jpeg;*.webp;*.bmp)\0*.png;*.jpg;*.jpeg;*.webp;*.bmp\0All files\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return;
    fs::path src(file);
    std::wstring ext = src.extension().wstring();
    fs::path rel = fs::path(L"art") / (ui::themeId(ui::sel(ID_THEME)) + ext);
    std::error_code ec;
    fs::create_directories(g.dir / L"art", ec);
    fs::copy_file(src, g.dir / rel, fs::copy_options::overwrite_existing, ec);
    if (ec) { setStatus(L"Couldn't copy the picture: " + std::wstring(ec.message().begin(), ec.message().end())); return; }
    g.ini->load(); g.ini->set(artKey(), rel.string()); g.ini->save();
    loadArtForTheme();
    setStatus(L"Background art set for the " + ui::themeName(ui::sel(ID_THEME)) + L" theme.");
}

// The switches and the resolution list again, after Low-end mode changed config.ini underneath them.
static void showPerformanceSettings() {
    const Ini& i = *g.ini;
    const bool was = g.loading;
    g.loading = true;
    check(ID_EFFECTS, i.get("light_effects", "0") == "1");
    check(ID_BOOST, i.get("perf_boost", "0") == "1");
    check(ID_POWER, i.get("perf_power", "0") == "1");
    check(ID_BGLIMIT, i.get("bg_limit", "0") == "1");
    check(ID_VSYNC, i.get("vsync_off", "0") == "1");
    check(ID_GAMEBAR, gameBarCaptureOff());
    std::string res = i.get("play_resolution", "0");
    int sel = 0;
    for (size_t k = 0; k < g.sizes.size(); k++)
        if (res == std::to_string(g.sizes[k].w) + "x" + std::to_string(g.sizes[k].h)) sel = (int)k + 1;
    ui::setSel(ID_PLAYRES, sel);
    g.loading = was;
}

static void showFindings(const std::wstring& title, const std::vector<Finding>& all) {
    std::vector<ui::ReportLine> lines;
    for (const auto& f : all)
        lines.push_back({ f.level == Finding::Warn ? ui::Dot::Amber : f.level == Finding::Good ? ui::Dot::Green : ui::Dot::Grey, f.text });
    ui::showReport(title, lines);
}

// Pings for 10 seconds on a thread; WM_NETDONE brings the findings back to the window.
constexpr UINT WM_NETDONE = WM_APP + 40;
static bool g_netRunning = false;
static void checkNet() {
    if (g_netRunning) return;
    struct Job { HWND wnd; bool steady; };
    auto* job = new Job{ g.wnd, checked(ID_WIFI) };
    HANDLE t = CreateThread(nullptr, 0, [](LPVOID p) -> DWORD {
        Job j = *static_cast<Job*>(p); delete static_cast<Job*>(p);
        auto* found = new std::vector<Finding>(checkConnection(j.steady));
        if (!PostMessageW(j.wnd, WM_NETDONE, 0, (LPARAM)found)) delete found;
        return 0;
    }, job, 0, nullptr);
    if (!t) { delete job; return; }
    CloseHandle(t);
    g_netRunning = true;
    setStatus(L"Checking your connection for 10 seconds...");
}
static void showNet(std::vector<Finding>* found) {
    g_netRunning = false;
    int warn = 0;
    for (const auto& f : *found) warn += f.level == Finding::Warn;
    showFindings(!warn ? L"Your connection looks fine" : L"Your connection", *found);
    delete found;
    setStatus(L"Connection checked. Try it again while it lags: that says the most.");
}

static void lowEndMode(bool on) {
    g.ini->load();
    if (on) {
        LowEndPlan plan = planLowEnd(readPc(), g.sizes);
        std::map<std::string, std::string> before;
        for (const auto& [k, v] : plan.ini) { before[k] = g.ini->get(k, "0"); g.ini->set(k, v); }
        if (!gameBarCaptureOff()) {
            before["gamebar"] = "0"; plan.ini["gamebar"] = "1";
            g.ini->set("client_prev_gamebar", turnGameBarCaptureOff());
            plan.notes.push_back({ Finding::Good, L"Turned off Game Bar's background recording. Its clips and screenshots stop working until you switch it back." });
        }
        if (plan.fastGpu) { before["gpu"] = setGameGpuPreference("2"); plan.ini["gpu"] = "2"; }
        g.ini->set("client_lowend", "1");
        g.ini->set("client_lowend_before", packSettings(before));
        g.ini->set("client_lowend_set", packSettings(plan.ini));
        g.ini->save();
        if (!windowsGameModeOn()) plan.notes.push_back({ Finding::Warn, L"Windows Game Mode is off: turn it on in Settings > Gaming > Game Mode." });
        if (checked(ID_SHADERS)) plan.notes.push_back({ Finding::Warn, L"ESTN shaders are on and cost FPS: turn them off under Sky and shaders." });
        int p = comboSel(ID_PROFILE);
        if (p >= 0 && p < (int)g.profiles.size())
            for (const auto& f : checkPacks(g.profiles[p])) if (f.level == Finding::Warn) plan.notes.push_back(f);
        showPerformanceSettings();
        showFindings(L"Low-end mode is on", plan.notes);
        setStatus(L"Low-end mode on. Start the game with Play. Switching it off puts your settings back.");
    } else {
        auto before = unpackSettings(g.ini->get("client_lowend_before", "")), set = unpackSettings(g.ini->get("client_lowend_set", ""));
        std::map<std::string, std::string> now;
        for (const auto& [k, v] : set) if (k != "gpu" && k != "gamebar") now[k] = g.ini->get(k, "0");
        for (const auto& [k, v] : settingsToRestore(before, set, now)) g.ini->set(k, v);
        if (set.count("gamebar") && gameBarCaptureOff()) restoreGameBarCapture(g.ini->get("client_prev_gamebar", ""));
        if (set.count("gpu")) {
            std::string current = setGameGpuPreference(before["gpu"]);
            if (current != "2") setGameGpuPreference(current);      // changed in Windows since: that choice stays
        }
        g.ini->set("client_lowend", "0");
        g.ini->save();
        showPerformanceSettings();
        setStatus(L"Low-end mode off: your settings are back to how they were. Anything you changed yourself since then stays.");
    }
}

// Looks, changes nothing: heavy packs, overlays in the running game, mouse rate, the watcher's notes.
static void checkPc() {
    std::vector<Finding> all;
    auto add = [&](const std::vector<Finding>& f) { all.insert(all.end(), f.begin(), f.end()); };
    int p = comboSel(ID_PROFILE);
    if (p >= 0 && p < (int)g.profiles.size()) add(checkPacks(g.profiles[p]));
    add(checkOverlays(findProcess(GAME_EXE), g.dir));
    add({ checkMouse(g.mouse.rate()) });
    add(checkWatcher(g.dir, checked(ID_WATCH)));
    std::stable_sort(all.begin(), all.end(), [](const Finding& a, const Finding& b) { return (a.level == Finding::Warn) > (b.level == Finding::Warn); });
    int warn = 0;
    for (const auto& f : all) warn += f.level == Finding::Warn;
    showFindings(!warn ? L"Nothing to fix" : warn == 1 ? L"1 thing worth fixing" : std::to_wstring(warn) + L" things worth fixing", all);
}

static void onEvent(int id, ui::Ev ev) {
    if (ev == ui::Ev::Clicked) {
        if (id == ID_APPLY) applyVisuals();
        else if (id == ID_CHECK_NOW) checkPc();
        else if (id == ID_NET_NOW) checkNet();
        else if (id == ID_ART_PICK) pickArt();
        else if (id == ID_ART_CLEAR) {
            g.ini->load(); g.ini->set(artKey(), ""); g.ini->save();
            loadArtForTheme();
            setStatus(L"Background art removed for the " + ui::themeName(ui::sel(ID_THEME)) + L" theme.");
        }
        else if (id == ID_PLAY) play();
        else if (id == ID_INJECT) tryInject();
        return;
    }
    switch (id) {
    case ID_NOUPDATE: {
        bool want = checked(ID_NOUPDATE);
        std::wstring err = setStoreAutoUpdatesElevated(want);
        check(ID_NOUPDATE, storeAutoUpdatesBlocked());
        if (err == L"cancelled") setStatus(L"Cancelled: nothing changed.");
        else if (!err.empty()) setStatus(L"Couldn't change Store updates: " + err);
        else setStatus(storeAutoUpdatesBlocked()
            ? L"Store auto-updates are off (for all Store apps). Also turn off automatic updates in the Xbox app's settings. Untick to turn them back on."
            : L"Store auto-updates are back to how they were.");
        return;
    }
    case ID_GAMEBAR:
        if (checked(ID_GAMEBAR)) {
            std::string prev = turnGameBarCaptureOff();
            g.ini->load(); g.ini->set("client_prev_gamebar", prev); g.ini->save();
            setStatus(L"Game Bar capture is off (background recording, clips and screenshots). Untick to put it back.");
        } else {
            g.ini->load(); restoreGameBarCapture(g.ini->get("client_prev_gamebar", "")); g.ini->save();
            setStatus(L"Game Bar capture is back to how it was.");
        }
        check(ID_GAMEBAR, gameBarCaptureOff());
        return;
    case ID_THEME: {
        std::wstring id = ui::themeId(ui::sel(ID_THEME));
        g.ini->load(); g.ini->set("client_theme", narrow(id)); g.ini->save();
        ui::setTheme(id);
        loadArtForTheme();
        setStatus(L"Theme: " + ui::themeName(ui::sel(ID_THEME)) + L".");
        return;
    }
    case ID_LOWEND:
        lowEndMode(checked(ID_LOWEND));
        return;
    case ID_WIFI:
        saveHurtcam();
        setStatus(checked(ID_WIFI) ? L"Steady Wi-Fi on while Minecraft runs. If you walk around with a laptop, it may hold on to a far router longer."
                                   : L"Steady Wi-Fi off: Windows' Wi-Fi settings go back.");
        return;
    case ID_NETLINE:
        saveHurtcam();
        setStatus(checked(ID_NETLINE) ? L"Ping shows in the game's corner. It's the ping to your router and the internet, not to the game's server." : L"Ping display off.");
        return;
    case ID_EFFECTS:
        saveHurtcam();
        setStatus(checked(ID_EFFECTS) ? L"Fewer effects: fewer particles, no rain or snow (applies live)." : L"All effects are back (applies live).");
        return;
    case ID_FPSCAP:
        saveHurtcam();
        setStatus(comboSel(ID_FPSCAP) == 0 ? L"No FPS cap."
            : comboSel(ID_FPSCAP) == 1 ? L"FPS held just under your screen's refresh rate (applies live). Best with G-Sync or FreeSync on."
            : L"FPS cap set (applies live).");
        return;
    case ID_PLAYRES:
        saveHurtcam();
        setStatus(comboSel(ID_PLAYRES) ? L"Your screen switches when the game is in front, and goes back when it closes. The picture gets softer."
                                       : L"Your screen's resolution is left alone.");
        return;
    case ID_WATCH:
        saveHurtcam();
        setStatus(checked(ID_WATCH) ? L"Watching while you play. Warnings show in the game's bottom-left corner." : L"Watcher off.");
        return;
    case ID_FRAMETIMER:
        saveHurtcam();
        setStatus(checked(ID_FRAMETIMER) ? L"Frame timer on: play a normal match. The result is frame_timer.txt, next to the client."
                                         : L"Frame timer off. The last result stays in frame_timer.txt, next to the client.");
        return;
    case ID_LATENCY:
        saveHurtcam();
        setStatus(checked(ID_LATENCY) ? L"Low latency on: start the game with Play (a running game only gets it partly)."
                                      : L"Low latency off (applies live).");
        return;
    case ID_BOOST:
        saveHurtcam();
        setStatus(checked(ID_BOOST) ? L"Priority boost on (applies live while the game runs)." : L"Priority boost off.");
        return;
    case ID_POWER:
        saveHurtcam();
        setStatus(checked(ID_POWER) ? L"Best performance power mode while Minecraft runs; your usual mode comes back after."
                                    : L"Power mode left to Windows.");
        return;
    case ID_SHADERS: saveHurtcam(); if (checked(ID_SHADERS)) prepareEstnNow(); return;
    case ID_VSYNC:
        saveHurtcam();
        setStatus(checked(ID_VSYNC)
            ? L"VSync off: start the game with Play (a game that is already running stays capped until it restarts)."
            : L"VSync back to the game's own setting (applies live).");
        return;
    case ID_SKYSHIFT: refreshLabels(); if (ev == ui::Ev::Committed) saveVisualChoices(); return;
    case ID_STRENGTH: case ID_DURATION: case ID_DIP: case ID_ANGLE:
        refreshLabels(); if (ev == ui::Ev::Committed) saveHurtcam(); return;
    }
    refreshLabels();
    if (id >= ID_HC_ON && id < ID_PLAY) saveHurtcam();
    else if (id >= ID_HANDBOB && id < ID_APPLY) saveVisualChoices();
}

static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    LRESULT r = 0;
    if (ui::handle(h, msg, wp, lp, r)) return r;
    switch (msg) {
    case WM_INPUT: {                            // only the client's own window: measures the polling rate
        static const double freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return (double)f.QuadPart; }();
        LARGE_INTEGER now; QueryPerformanceCounter(&now);
        g.mouse.event(now.QuadPart / freq);
        break;                                  // DefWindowProc cleans up after it
    }
    case WM_NETDONE: showNet(reinterpret_cast<std::vector<Finding>*>(lp)); return 0;
    case WM_TIMER:
        if (wp == TIMER_STATUS) updateStatusLine();
        else if (wp == TIMER_WAITGAME) {
            ++g.waitTicks;
            if (findProcess(GAME_EXE)) {
                static int seenAt = 0;
                if (!seenAt) seenAt = g.waitTicks;
                if (g.waitTicks - seenAt >= 3) {   // ~0.3 s after the game appeared: before it loads its shaders
                    KillTimer(h, TIMER_WAITGAME);
                    seenAt = 0; g.waitTicks = 0;
                    tryInject();
                }
            } else if (g.waitTicks > 1200) {       // 2 minutes
                KillTimer(h, TIMER_WAITGAME);
                g.waitTicks = 0;
                setStatus(L"Minecraft didn't start. Start it yourself, then press Inject.");
            }
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc >= 3 && wcscmp(argv[1], L"--store-autoupdate") == 0)   // the elevated helper (started via the UAC prompt)
        return storeAutoUpdateHelper(argv[2]);
    if (argc >= 3 && wcscmp(argv[1], L"--prepare-sky") == 0) {    // testing: --prepare-sky <out dir> [game Content dir]
        int ready = 0, total = 0;
        fs::path content = findGameContent(argc >= 4 ? fs::path(argv[3]) : fs::path());
        std::wstring st = content.empty() ? L"game not found" : prepareKit(IDR_SKY_KIT, L"Sky shader", content, argv[2], ready, total);
        std::wofstream(fs::path(argv[2]) / L"status.txt") << st << L"\n";
        return ready == total && total > 0 ? 0 : 1;
    }
    if (argc >= 3 && wcscmp(argv[1], L"--prepare-estn") == 0) {   // testing: --prepare-estn <out dir> [game Content dir]
        int ready = 0, total = 0;
        fs::path content = findGameContent(argc >= 4 ? fs::path(argv[3]) : fs::path());
        std::wstring st = content.empty() ? L"game not found" : prepareEstn(content, argv[2], ready, total);
        std::wofstream(fs::path(argv[2]) / L"status.txt") << st << L"\n";
        return ready == total && total > 0 ? 0 : 1;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    g.dir = fs::path(exe).parent_path();
    g.packsDir = g.dir / L"packs";
    g.dll = g.dir / L"OldFeel.dll";
    static Ini ini(g.dir / L"config.ini");
    ini.load();
    g.ini = &ini;
    std::wstring setupNote = unpackEmbedded(g.dir);   // OldFeel.dll + packs, if missing or outdated
    g.packs = loadClientPacks(g.packsDir);
    g.profiles = listProfiles();

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"OldFeelClient";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(0x16, 0x18, 0x1d));
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    RegisterClassW(&wc);

    build();
    loadState();
    g.wnd = CreateWindowW(wc.lpszClassName, L"OldFeel", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                          CW_USEDEFAULT, CW_USEDEFAULT, 480, 640, nullptr, nullptr, inst, nullptr);
    { std::string th = g.ini->get("client_theme", ""); ui::setTheme(std::wstring(th.begin(), th.end())); }
    if (!ui::start(g.wnd, onEvent, VERSION)) {
        MessageBoxW(nullptr, L"Couldn't start the window's graphics (Direct2D).", L"OldFeel", MB_ICONERROR);
        return 1;
    }
    loadArtForTheme();
    RAWINPUTDEVICE mouse{ 1, 2, 0, g.wnd };
    RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
    if (!setupNote.empty()) setStatus(setupNote);
    if (g.packs.empty()) setStatus(L"No packs found next to the client (packs\\ folder missing).");
    if (g.profiles.empty()) setStatus(L"No Minecraft profile found under %APPDATA%\\Minecraft Bedrock\\Users.");
    else if (!windowsGameModeOn()) setStatus(L"Tip: Windows Game Mode is off. Turning it on (Settings > Gaming > Game Mode) usually helps FPS.");
    SetTimer(g.wnd, TIMER_STATUS, 1000, nullptr);
    ShowWindow(g.wnd, show);

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}
