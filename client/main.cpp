// OldFeel client: one window for the 1.16 / 1.18 visuals (installed and switched on as packs behind
// the scenes), the hurt camera settings (config.ini, applied live by the DLL) and Play / Inject.

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <cmath>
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
#include "../shared/inject.h"

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace fs = std::filesystem;

static const wchar_t* GAME_EXE = L"Minecraft.Windows.exe";

enum Id {
    ID_HANDBOB = 100, ID_HB_NORMAL, ID_HB_JAVA, ID_SWING, ID_LOOK, ID_HURTCOL, ID_FP118, ID_SKY118, ID_SKYFIX, ID_SKYSHIFT, ID_PROFILE, ID_APPLY,
    ID_HC_ON = 200, ID_SHADERS, ID_STRENGTH, ID_DURATION, ID_MODE, ID_DIP, ID_ANGLE, ID_FRONTDIP, ID_FLIP, ID_PATHS,
    ID_PLAY = 300, ID_INJECT, ID_STATUS, ID_NOUPDATE,
    TIMER_STATUS = 1, TIMER_WAITGAME = 2,
};

struct App {
    HWND wnd{}, status{};
    HFONT font{};
    fs::path dir, packsDir, dll;
    Ini* ini{};
    std::vector<ClientPack> packs;
    std::vector<Profile> profiles;
    HWND c[400]{};             // controls by id
    HWND lbl[400]{};           // value labels next to sliders
    int waitTicks = 0;
    bool loading = false;
} g;

// ---------------- helpers ----------------

static std::string narrow(const std::wstring& s) {   // profile ids are plain ASCII (digits / "Shared")
    std::string o;
    for (wchar_t ch : s) o += static_cast<char>(ch);
    return o;
}

static HWND make(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id = 0) {
    HWND h_ = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, g.wnd,
                              (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(h_, WM_SETFONT, (WPARAM)g.font, TRUE);
    if (id) g.c[id] = h_;
    return h_;
}

static bool checked(int id) { return SendMessageW(g.c[id], BM_GETCHECK, 0, 0) == BST_CHECKED; }
static void check(int id, bool on) { SendMessageW(g.c[id], BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0); }
static int slider(int id) { return (int)SendMessageW(g.c[id], TBM_GETPOS, 0, 0); }

static void slider(int id, int x, int y, const wchar_t* label, int lo, int hi, int pos) {
    make(L"STATIC", label, 0, x, y + 4, 110, 20);
    HWND t = make(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS, x + 110, y, 230, 28, id);
    SendMessageW(t, TBM_SETRANGE, TRUE, MAKELPARAM(lo, hi));
    SendMessageW(t, TBM_SETPOS, TRUE, pos);
    g.lbl[id] = make(L"STATIC", L"", 0, x + 345, y + 4, 70, 20);
}

static void combo(int id, int x, int y, int w, const std::vector<std::wstring>& items, int sel) {
    HWND cb = make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x, y, w, 200, id);
    for (const auto& s : items) SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)s.c_str());
    SendMessageW(cb, CB_SETCURSEL, sel, 0);
}

static int comboSel(int id) { return (int)SendMessageW(g.c[id], CB_GETCURSEL, 0, 0); }

static void setStatus(const std::wstring& s) { SetWindowTextW(g.status, s.c_str()); }

// ---------------- hurt camera <-> config.ini ----------------

static const int PATHS_VALUE[] = { 3, 1, 2 };   // combo index -> hurtcam_paths

static void refreshLabels() {
    wchar_t buf[64];
    swprintf(buf, 64, L"%d%% (%.1f°)", slider(ID_STRENGTH), 14.0 * slider(ID_STRENGTH) / 100.0); SetWindowTextW(g.lbl[ID_STRENGTH], buf);
    swprintf(buf, 64, L"%d ms", slider(ID_DURATION)); SetWindowTextW(g.lbl[ID_DURATION], buf);
    swprintf(buf, 64, L"%d°", slider(ID_DIP)); SetWindowTextW(g.lbl[ID_DIP], buf);
    swprintf(buf, 64, L"%d°", slider(ID_ANGLE)); SetWindowTextW(g.lbl[ID_ANGLE], buf);
    swprintf(buf, 64, L"%+.2f", slider(ID_SKYSHIFT) / 100.0); SetWindowTextW(g.lbl[ID_SKYSHIFT], buf);
    EnableWindow(g.c[ID_SKYSHIFT], checked(ID_SKYFIX));
    int mode = comboSel(ID_MODE);
    EnableWindow(g.c[ID_DIP], mode == 4);
    EnableWindow(g.c[ID_ANGLE], mode == 3);
    EnableWindow(g.c[ID_FRONTDIP], mode == 2);
    EnableWindow(g.c[ID_FLIP], mode == 2 || mode == 4);
    EnableWindow(g.c[ID_HB_NORMAL], checked(ID_HANDBOB));
    EnableWindow(g.c[ID_HB_JAVA], checked(ID_HANDBOB));
}

static void saveHurtcam() {
    if (g.loading) return;
    g.ini->load();   // pick up edits made by hand in the meantime
    g.ini->set("hurtcam", checked(ID_HC_ON) ? "1" : "0");
    g.ini->set("shaders", checked(ID_SHADERS) ? "1" : "0");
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
            UpdateWindow(g.wnd);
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
    setStatus(err.empty() ? L"Visuals applied (" + std::to_wstring(on.size()) + L" pack(s) on)." + imp + skyNote : err);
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
    std::wstring s = pid ? (isModuleLoaded(pid, L"OldFeel.dll") ? L"Game running, OldFeel active." : L"Game running, OldFeel not injected yet.")
                         : L"Game not running.";
    wchar_t cur[256];
    GetWindowTextW(g.status, cur, 256);
    if (wcsncmp(cur, L"Game ", 5) == 0 || cur[0] == 0) setStatus(s);   // don't overwrite action results
}

// ---------------- window ----------------

static void build() {
    int y = 12;
    make(L"BUTTON", L"Visuals (applied when the game is closed)", BS_GROUPBOX, 10, y, 450, 339); y += 24;
    make(L"BUTTON", L"1.16 hand bob", BS_AUTOCHECKBOX | WS_TABSTOP, 24, y, 130, 22, ID_HANDBOB);
    make(L"BUTTON", L"normal", BS_AUTORADIOBUTTON | WS_GROUP, 160, y, 80, 22, ID_HB_NORMAL);
    make(L"BUTTON", L"for Java 1.7 Animations pack", BS_AUTORADIOBUTTON, 240, y, 210, 22, ID_HB_JAVA); y += 26;
    make(L"BUTTON", L"1.16 item swing (no idle breathing bob)", BS_AUTOCHECKBOX | WS_TABSTOP | WS_GROUP, 24, y, 400, 22, ID_SWING); y += 26;
    make(L"BUTTON", L"1.18 first person (shield, bow, crossbow, item-swap dip)", BS_AUTOCHECKBOX | WS_TABSTOP, 24, y, 420, 22, ID_FP118); y += 26;
    make(L"BUTTON", L"1.18 look (textures, particles, third-person animations)", BS_AUTOCHECKBOX | WS_TABSTOP, 24, y, 420, 22, ID_LOOK); y += 26;
    make(L"BUTTON", L"1.18 sky (clouds, fog and sky tint)", BS_AUTOCHECKBOX | WS_TABSTOP, 24, y, 420, 22, ID_SKY118); y += 26;
    make(L"BUTTON", L"Fix custom skies in my packs (drawn too high / stretched)", BS_AUTOCHECKBOX | WS_TABSTOP, 24, y, 420, 22, ID_SKYFIX); y += 26;
    slider(ID_SKYSHIFT, 44, y, L"Sky shift", -50, 50, 20); y += 34;
    make(L"BUTTON", L"Stronger hurt colour on players", BS_AUTOCHECKBOX | WS_TABSTOP, 24, y, 400, 22, ID_HURTCOL); y += 26;
    make(L"BUTTON", L"ESTN shaders (takes effect on the next game start)", BS_AUTOCHECKBOX | WS_TABSTOP, 24, y, 420, 22, ID_SHADERS); y += 26;
    make(L"BUTTON", L"Stop Microsoft Store auto-updates (keeps Minecraft on this version)", BS_AUTOCHECKBOX | WS_TABSTOP, 24, y, 425, 22, ID_NOUPDATE); y += 30;
    if (!estnKitPresent()) {
        SetWindowTextW(g.c[ID_SHADERS], L"ESTN shaders (not included in this client)");
        EnableWindow(g.c[ID_SHADERS], FALSE);
    }
    make(L"STATIC", L"Profile:", 0, 24, y + 3, 60, 20);
    std::vector<std::wstring> names;
    for (const auto& p : g.profiles) names.push_back(p.id + (&p == &g.profiles[0] ? L"  (last used)" : L""));
    combo(ID_PROFILE, 84, y, 250, names, 0);
    make(L"BUTTON", L"Apply visuals", BS_PUSHBUTTON | WS_TABSTOP, 344, y - 1, 104, 26, ID_APPLY);

    y = 362;
    make(L"BUTTON", L"Hurt camera (applies live)", BS_GROUPBOX, 10, y, 450, 300); y += 24;
    make(L"BUTTON", L"OldFeel hurt camera on", BS_AUTOCHECKBOX | WS_TABSTOP, 24, y, 300, 22, ID_HC_ON); y += 28;
    slider(ID_STRENGTH, 24, y, L"Strength", 0, 150, 50); y += 32;
    slider(ID_DURATION, 24, y, L"Length", 200, 1000, 500); y += 34;
    make(L"STATIC", L"Direction", 0, 24, y + 3, 110, 20);
    combo(ID_MODE, 134, y, 314, { L"Same side every hit", L"Random left/right", L"Toward the attacker",
                                  L"Fixed angle", L"Attacker side + dip" }, 4); y += 32;
    slider(ID_DIP, 24, y, L"Dip (side + dip)", 0, 90, 75); y += 32;
    slider(ID_ANGLE, 24, y, L"Angle (fixed)", -180, 180, -20); y += 32;
    make(L"BUTTON", L"Front hits dip down", BS_AUTOCHECKBOX | WS_TABSTOP, 24, y, 200, 22, ID_FRONTDIP);
    make(L"BUTTON", L"Swap left/right", BS_AUTOCHECKBOX | WS_TABSTOP, 240, y, 200, 22, ID_FLIP); y += 30;
    make(L"STATIC", L"Draw on", 0, 24, y + 3, 110, 20);
    combo(ID_PATHS, 134, y, 314, { L"Screen + hand (like the game)", L"Screen only", L"Hand only" }, 0);

    y = 674;
    make(L"BUTTON", L"Play", BS_DEFPUSHBUTTON | WS_TABSTOP, 10, y, 220, 34, ID_PLAY);
    make(L"BUTTON", L"Inject into running game", BS_PUSHBUTTON | WS_TABSTOP, 240, y, 220, 34, ID_INJECT);
    g.status = make(L"STATIC", L"", SS_LEFT, 12, y + 44, 448, 36, ID_STATUS);
}

static void loadState() {
    g.loading = true;
    Ini& i = *g.ini;
    check(ID_HC_ON, i.get("hurtcam", "1") == "1");
    check(ID_SHADERS, i.get("shaders", "0") == "1");
    check(ID_NOUPDATE, storeAutoUpdatesBlocked());   // the real state, read from the registry
    SendMessageW(g.c[ID_STRENGTH], TBM_SETPOS, TRUE, (int)(i.getNum("hurtcam_strength", 0.5) * 100 + 0.5));
    SendMessageW(g.c[ID_DURATION], TBM_SETPOS, TRUE, (int)i.getNum("hurtcam_duration_ms", 500));
    SendMessageW(g.c[ID_MODE], CB_SETCURSEL, (int)i.getNum("hurtcam_dir_mode", 4), 0);
    SendMessageW(g.c[ID_DIP], TBM_SETPOS, TRUE, (int)i.getNum("hurtcam_dip_deg", 75));
    SendMessageW(g.c[ID_ANGLE], TBM_SETPOS, TRUE, (int)i.getNum("hurtcam_dir_deg", -20));
    check(ID_FRONTDIP, i.get("hurtcam_pitch_flip", "0") == "1");
    check(ID_FLIP, i.get("hurtcam_dir_flip", "0") == "1");
    int paths = (int)i.getNum("hurtcam_paths", 3);
    SendMessageW(g.c[ID_PATHS], CB_SETCURSEL, paths == 1 ? 1 : paths == 2 ? 2 : 0, 0);

    // visuals: saved choice, else what's actually switched on in the last-used profile
    std::string prof = i.get("client_profile", "");
    for (size_t k = 0; k < g.profiles.size(); k++)
        if (narrow(g.profiles[k].id) == prof) SendMessageW(g.c[ID_PROFILE], CB_SETCURSEL, k, 0);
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
    SendMessageW(g.c[ID_SKYSHIFT], TBM_SETPOS, TRUE, (int)std::lround(i.getNum("client_sky_shift", 0.20) * 100));
    g.loading = false;
    refreshLabels();
}

static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if (id == ID_APPLY) applyVisuals();
        else if (id == ID_PLAY) play();
        else if (id == ID_INJECT) tryInject();
        else if (id == ID_NOUPDATE && code == BN_CLICKED) {
            bool want = checked(ID_NOUPDATE);
            std::wstring err = setStoreAutoUpdatesElevated(want);
            check(ID_NOUPDATE, storeAutoUpdatesBlocked());
            if (err == L"cancelled") setStatus(L"Cancelled: nothing changed.");
            else if (!err.empty()) setStatus(L"Couldn't change Store updates: " + err);
            else setStatus(storeAutoUpdatesBlocked()
                ? L"Store auto-updates are off (for all Store apps). Also turn off automatic updates in the Xbox app's settings. Untick to turn them back on."
                : L"Store auto-updates are back to how they were.");
        }
        else if (id == ID_SHADERS && code == BN_CLICKED) { saveHurtcam(); if (checked(ID_SHADERS)) prepareEstnNow(); }
        else if (id >= ID_HC_ON && id < ID_PLAY && (code == BN_CLICKED || code == CBN_SELCHANGE)) { refreshLabels(); saveHurtcam(); }
        else if (id >= ID_HANDBOB && id < ID_APPLY && (code == BN_CLICKED || code == CBN_SELCHANGE)) { refreshLabels(); saveVisualChoices(); }
        return 0;
    }
    case WM_HSCROLL:
        refreshLabels();
        if (LOWORD(wp) == TB_ENDTRACK || LOWORD(wp) == TB_THUMBPOSITION || LOWORD(wp) == TB_LINEUP ||
            LOWORD(wp) == TB_LINEDOWN || LOWORD(wp) == TB_PAGEUP || LOWORD(wp) == TB_PAGEDOWN) {
            if ((HWND)lp == g.c[ID_SKYSHIFT]) saveVisualChoices(); else saveHurtcam();
        }
        return 0;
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
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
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
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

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

    NONCLIENTMETRICSW ncm{ sizeof(ncm) };
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
    g.font = CreateFontIndirectW(&ncm.lfMessageFont);

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"OldFeelClient";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    RegisterClassW(&wc);

    RECT r{ 0, 0, 470, 759 };
    AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
    g.wnd = CreateWindowW(wc.lpszClassName, L"OldFeel", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                          CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, nullptr, nullptr, inst, nullptr);
    build();
    loadState();
    if (!setupNote.empty()) setStatus(setupNote);
    if (g.packs.empty()) setStatus(L"No packs found next to the client (packs\\ folder missing).");
    if (g.profiles.empty()) setStatus(L"No Minecraft profile found under %APPDATA%\\Minecraft Bedrock\\Users.");
    SetTimer(g.wnd, TIMER_STATUS, 1000, nullptr);
    ShowWindow(g.wnd, show);

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0)) {
        if (!IsDialogMessageW(g.wnd, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    return 0;
}
