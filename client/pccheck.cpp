#include "pccheck.h"
#include <windows.h>
#include <tlhelp32.h>
#include <algorithm>
#include <fstream>
#include <set>

// ---------------- texture packs ----------------

bool imageSize(const fs::path& file, int& w, int& h) {
    std::ifstream f(file, std::ios::binary);
    unsigned char b[26] = {};
    f.read(reinterpret_cast<char*>(b), sizeof(b));
    if (f.gcount() < 18) return false;
    static const unsigned char PNG[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
    if (f.gcount() >= 24 && memcmp(b, PNG, 8) == 0) {
        w = b[16] << 24 | b[17] << 16 | b[18] << 8 | b[19];
        h = b[20] << 24 | b[21] << 16 | b[22] << 8 | b[23];
        return w > 0 && h > 0;
    }
    if (b[0] == 0xFF && b[1] == 0xD8) {                       // jpg: walk the segments to the frame header
        f.clear(); f.seekg(2);
        for (int i = 0; i < 200; i++) {
            unsigned char s[4];
            if (!f.read(reinterpret_cast<char*>(s), 4) || s[0] != 0xFF) return false;
            int len = s[2] << 8 | s[3];
            if (s[1] >= 0xC0 && s[1] <= 0xCF && s[1] != 0xC4 && s[1] != 0xC8 && s[1] != 0xCC) {
                unsigned char d[5];
                if (!f.read(reinterpret_cast<char*>(d), 5)) return false;
                h = d[1] << 8 | d[2]; w = d[3] << 8 | d[4];
                return w > 0 && h > 0;
            }
            f.seekg(len - 2, std::ios::cur);
        }
        return false;
    }
    std::wstring ext = file.extension().wstring();
    if (_wcsicmp(ext.c_str(), L".tga") == 0 && (b[2] == 2 || b[2] == 3 || b[2] == 10 || b[2] == 11) && (b[16] == 24 || b[16] == 32 || b[16] == 8)) {
        w = b[12] | b[13] << 8; h = b[14] | b[15] << 8;
        return w > 0 && h > 0;
    }
    return false;
}

static bool isImage(const fs::path& p) {
    std::wstring e = p.extension().wstring();
    return _wcsicmp(e.c_str(), L".png") == 0 || _wcsicmp(e.c_str(), L".tga") == 0 || _wcsicmp(e.c_str(), L".jpg") == 0 || _wcsicmp(e.c_str(), L".jpeg") == 0;
}

// The usual width of a pack's block textures: the middle one, so a few odd sizes don't matter.
static int blockSize(const fs::path& root) {
    std::vector<int> widths;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root / L"textures" / L"blocks", fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end && widths.size() < 3000; it.increment(ec)) {
        int w, h;
        if (it->is_regular_file(ec) && isImage(it->path()) && imageSize(it->path(), w, h)) widths.push_back(w);
    }
    if (widths.size() < 5) return 0;                          // changes only a few blocks, or encrypted
    std::nth_element(widths.begin(), widths.begin() + widths.size() / 2, widths.end());
    return widths[widths.size() / 2];
}

static int skySize(const fs::path& root) {
    fs::path dir = root / L"textures" / L"environment" / L"overworld_cubemap";
    std::error_code ec;
    int best = 0;
    for (const auto& f : fs::directory_iterator(dir, ec)) {
        int w, h;
        if (isImage(f.path()) && imageSize(f.path(), w, h)) best = std::max(best, w);
    }
    return best;
}

std::vector<Finding> checkPacks(const Profile& profile) {
    std::vector<Finding> out;
    int looked = 0;
    for (const auto& p : activePacks(profile)) {
        if (p.ours) continue;
        looked++;
        int blocks = 0, sky = 0;
        for (const auto& root : p.roots) {                    // the pack, then its chosen sub-pack
            if (int b = blockSize(root)) blocks = b;
            if (int s = skySize(root)) sky = s;
        }
        if (blocks >= 128)
            out.push_back({ Finding::Warn, p.name + L": " + std::to_wstring(blocks) + L"x block textures. A 16x-64x pack is much lighter on the graphics card." });
        if (sky >= 2048)
            out.push_back({ Finding::Warn, p.name + L": very large sky images (" + std::to_wstring(sky) + L" px). Heavy on graphics memory." });
    }
    if (out.empty())
        out.push_back(looked ? Finding{ Finding::Good, L"Texture packs: nothing heavy in " + std::to_wstring(looked) + (looked == 1 ? L" active pack." : L" active packs.") }
                             : Finding{ Finding::Good, L"Texture packs: none active besides OldFeel's." });
    return out;
}

// ---------------- overlays ----------------

struct KnownDll { const wchar_t* dll; const wchar_t* name; };
static const KnownDll OVERLAYS[] = {
    { L"DiscordHook64.dll", L"Discord overlay" }, { L"gameoverlayrenderer64.dll", L"Steam overlay" },
    { L"nvspcap64.dll", L"NVIDIA overlay / recording" }, { L"RTSSHooks64.dll", L"RivaTuner (MSI Afterburner)" },
    { L"EOSOVH-Win64-Shipping.dll", L"Epic overlay" }, { L"graphics-hook64.dll", L"OBS game capture" },
    { L"medal-hook64.dll", L"Medal recording" }, { L"owclient.dll", L"Overwolf" }, { L"OWExplorer.dll", L"Overwolf" },
    { L"fraps64.dll", L"Fraps" }, { L"bdcam64.dll", L"Bandicam" }, { L"Action_x64.dll", L"Mirillis Action" },
};

static bool under(const std::wstring& path, const std::wstring& dir) {
    return !dir.empty() && _wcsnicmp(path.c_str(), dir.c_str(), dir.size()) == 0;
}

std::vector<Finding> checkOverlays(unsigned long pid, const fs::path& clientDir) {
    if (!pid) return { { Finding::Info, L"Overlays: start Minecraft, then check again to see what hooks into it." } };
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
    if (s == INVALID_HANDLE_VALUE) return { { Finding::Info, L"Overlays: couldn't look into the game." } };
    wchar_t win[MAX_PATH]; GetWindowsDirectoryW(win, MAX_PATH);
    std::set<std::wstring> known, other;
    std::wstring gameDir;
    MODULEENTRY32W m{ sizeof(m) };
    for (BOOL ok = Module32FirstW(s, &m); ok; ok = Module32NextW(s, &m)) {
        std::wstring path = m.szExePath;
        if (gameDir.empty()) { gameDir = fs::path(path).parent_path().wstring(); continue; }   // the exe comes first
        bool hit = false;
        for (const auto& k : OVERLAYS) if (_wcsicmp(m.szModule, k.dll) == 0) { known.insert(k.name); hit = true; }
        // anything else that came from outside Windows, the game, the Store libraries and OldFeel
        if (!hit && !under(path, win) && !under(path, gameDir) && !under(path, clientDir.wstring()) &&
            path.find(L"\\WindowsApps\\") == std::wstring::npos) other.insert(m.szModule);
    }
    CloseHandle(s);
    std::vector<Finding> out;
    auto list = [](const std::set<std::wstring>& v) {
        std::wstring o; size_t n = 0;
        for (const auto& x : v) { if (n == 4) { o += L" and " + std::to_wstring(v.size() - 4) + L" more"; break; } o += (n++ ? L", " : L"") + x; }
        return o;
    };
    if (!known.empty()) out.push_back({ Finding::Warn, L"In the game now: " + list(known) + L". Turn off the ones you don't use." });
    if (!other.empty()) out.push_back({ Finding::Info, L"Also loaded into the game: " + list(other) + L"." });
    if (known.empty()) out.insert(out.begin(), { Finding::Good, L"Overlays: none of the usual ones are in the game." });
    return out;
}

// ---------------- watcher, mouse ----------------

std::vector<Finding> checkWatcher(const fs::path& dir, bool watcherOn) {
    std::ifstream f(dir / L"pc_watch.txt", std::ios::binary);
    if (!f) return { { Finding::Info, watcherOn ? L"Watcher: on, nothing recorded yet. Play for a few minutes first."
                                                : L"Watcher: off. Turn on \"Watch for lag causes\" to catch downloads and overheating." } };
    std::string line, net, heat;
    int minutes = 0;
    while (std::getline(f, line)) {
        if (line.rfind("minutes=", 0) == 0) minutes = atoi(line.c_str() + 8);
        if (line.rfind("net=", 0) == 0) net = line.substr(4);
        if (line.rfind("heat=", 0) == 0) heat = line.substr(5);
    }
    auto wide = [](const std::string& s) {
        std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size());
        return w;
    };
    std::vector<Finding> out;
    if (!net.empty()) out.push_back({ Finding::Warn, L"Last session: " + wide(net) + L". Pause downloads while you play." });
    if (!heat.empty()) out.push_back({ Finding::Warn, L"Last session: " + wide(heat) + L". Usually heat or a laptop's power limit: check fans and dust." });
    if (out.empty())
        out.push_back(minutes >= 10 ? Finding{ Finding::Good, L"Last session (" + std::to_wstring(minutes) + L" min): no downloads, the CPU kept its speed." }
                                    : Finding{ Finding::Info, L"Last session (" + std::to_wstring(minutes) + L" min): no downloads. Too short to judge heat, that takes 10 minutes." });
    return out;
}

void PollingMeter::event(double t) {
    if (last_ < 0 || t - last_ > 0.02) { start_ = t; count_ = 0; }     // the mouse stopped: start over
    last_ = t;
    count_++;
    double span = t - start_;
    if (span < 0.25) return;
    double hz = (count_ - 1) / span;
    for (int r : { 125, 250, 500, 1000, 2000, 4000, 8000 }) if (hz >= r * 0.7) best_ = std::max(best_, r);
    start_ = t; count_ = 1;
}

Finding checkMouse(int rate) {
    if (!rate) return { Finding::Info, L"Mouse: move it around over this window for a second, then check again." };
    std::wstring hz = std::to_wstring(rate) + L" Hz";
    if (rate >= 2000) return { Finding::Warn, L"Mouse: about " + hz + L". That costs CPU time in games; 1000 Hz is enough." };
    if (rate <= 250) return { Finding::Warn, L"Mouse: about " + hz + L", which is slow. Set 1000 Hz in its software if it can." };
    return { Finding::Good, L"Mouse: about " + hz + L", fine." };
}
