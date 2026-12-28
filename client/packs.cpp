#include "packs.h"
#include "skyfix.h"
#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

static std::string readFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    std::string s = ss.str();
    if (s.size() >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) s.erase(0, 3);
    return s;
}

// value of the first  "key" : "string"  after position `from`
static std::string jsonString(const std::string& s, const std::string& key, size_t from = 0) {
    size_t k = s.find("\"" + key + "\"", from);
    if (k == std::string::npos) return "";
    size_t q1 = s.find('"', s.find(':', k) + 1);
    size_t q2 = s.find('"', q1 + 1);
    return (q1 == std::string::npos || q2 == std::string::npos) ? "" : s.substr(q1 + 1, q2 - q1 - 1);
}

// contents of the first  "key" : [ ... ]  after `from`, e.g. "1, 1, 0"
static std::string jsonArray(const std::string& s, const std::string& key, size_t from = 0) {
    size_t k = s.find("\"" + key + "\"", from);
    if (k == std::string::npos) return "";
    size_t a = s.find('[', k), b = s.find(']', a);
    if (a == std::string::npos || b == std::string::npos) return "";
    std::string in = s.substr(a + 1, b - a - 1), out;
    for (char c : in) if (c != ' ' && c != '\t' && c != '\r' && c != '\n') out += c;
    std::string spaced;
    for (char c : out) { spaced += c; if (c == ',') spaced += ' '; }
    return spaced;
}

static std::string lower(std::string s) { std::transform(s.begin(), s.end(), s.begin(), ::tolower); return s; }

fs::path bedrockUsersDir() {
    // OLDFEEL_USERS_DIR points the client at a fake copy for testing
    wchar_t over[MAX_PATH];
    if (GetEnvironmentVariableW(L"OLDFEEL_USERS_DIR", over, MAX_PATH)) return fs::path(over);
    PWSTR appdata = nullptr;
    fs::path p;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appdata))) p = fs::path(appdata) / L"Minecraft Bedrock" / L"Users";
    CoTaskMemFree(appdata);
    return p;
}

std::vector<Profile> listProfiles() {
    std::vector<Profile> out;
    std::error_code ec;
    for (const auto& d : fs::directory_iterator(bedrockUsersDir(), ec)) {
        fs::path pe = d.path() / L"games" / L"com.mojang" / L"minecraftpe";
        fs::path opt = pe / L"options.txt";
        if (fs::exists(opt, ec)) out.push_back({ d.path().filename().wstring(), pe, fs::last_write_time(opt, ec) });
    }
    std::sort(out.begin(), out.end(), [](const Profile& a, const Profile& b) { return a.lastUsed > b.lastUsed; });
    return out;
}

std::vector<ClientPack> loadClientPacks(const fs::path& packsDir) {
    std::vector<ClientPack> out;
    std::error_code ec;
    for (const auto& d : fs::directory_iterator(packsDir, ec)) {
        fs::path m = d.path() / L"manifest.json";
        if (!fs::exists(m, ec)) continue;
        std::string s = readFile(m);
        size_t header = s.find("\"header\"");
        ClientPack p{ d.path().filename().string(), lower(jsonString(s, "uuid", header)), jsonArray(s, "version", header) };
        std::istringstream parts(readFile(d.path() / L"oldfeel_parts.txt"));
        for (std::string kind, name; parts >> kind >> name;) (kind == "copy" ? p.copies : p.merged).push_back(name);
        out.push_back(p);
    }
    return out;
}

// UUIDs of installed packs whose name starts with "OldFeel" (manual imports and client copies)
static std::set<std::string> oldFeelPackIds() {
    std::set<std::string> ids;
    fs::path shared = bedrockUsersDir() / L"Shared" / L"games" / L"com.mojang";
    std::error_code ec;
    for (const wchar_t* sub : { L"resource_packs", L"development_resource_packs" }) {
        for (const auto& d : fs::directory_iterator(shared / sub, ec)) {
            fs::path m = d.path() / L"manifest.json";
            if (!fs::exists(m, ec)) continue;
            std::string s = readFile(m);
            size_t header = s.find("\"header\"");
            std::string name = jsonString(s, "name", header);
            size_t start = name.find_first_not_of(" !");
            if (start != std::string::npos && name.compare(start, 7, "OldFeel") == 0) ids.insert(lower(jsonString(s, "uuid", header)));
        }
    }
    return ids;
}

static const char* SKYFIX_UUID = "3b1d6f52-5c2a-5e3e-8f0a-6b7c11d2e0f1";
static const char* SKYFIX_MODULE = "3b1d6f52-5c2a-5e3e-8f0a-6b7c11d2e0f2";

struct Entry { std::string id; std::string raw; };   // raw = the whole {...} object as written

static std::vector<Entry> readGlobalList(const fs::path& file) {
    std::vector<Entry> out;
    std::string s = readFile(file);
    int depth = 0;
    size_t start = 0;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '{') { if (depth++ == 0) start = i; }
        else if (s[i] == '}' && --depth == 0) {
            std::string raw = s.substr(start, i - start + 1);
            out.push_back({ lower(jsonString(raw, "pack_id")), raw });
        }
    }
    return out;
}

std::vector<std::string> activeClientPacks(const std::vector<ClientPack>& all, const Profile& profile) {
    std::vector<std::string> on;
    for (const auto& e : readGlobalList(profile.pe / L"global_resource_packs.json"))
        for (const auto& p : all) if (p.uuid == e.id) {
            on.push_back(p.folder);
            on.insert(on.end(), p.merged.begin(), p.merged.end());
            on.insert(on.end(), p.copies.begin(), p.copies.end());
        }
    return on;
}

std::vector<ClientPack> combinePacks(const std::vector<ClientPack>& all, const std::vector<ClientPack>& enabled) {
    for (const auto& c : all) {
        if (!c.combined()) continue;
        std::set<std::string> parts(c.copies.begin(), c.copies.end());
        parts.insert(c.merged.begin(), c.merged.end());
        size_t have = 0;
        for (const auto& p : enabled) have += parts.count(p.folder);
        if (have != parts.size()) continue;
        std::vector<ClientPack> out;
        bool placed = false;
        for (const auto& p : enabled) {
            if (!parts.count(p.folder)) out.push_back(p);
            else if (!placed) { out.push_back(c); placed = true; }
        }
        return out;
    }
    return enabled;
}

static void findManifests(const fs::path& dir, int depth, std::vector<fs::path>& out);

struct Installed { fs::path folder; std::string version; };

// Packs in a folder (and up to two levels of sub-folders), by header uuid.
static std::map<std::string, Installed> installedPacks(const fs::path& dir) {
    std::map<std::string, Installed> out;
    std::vector<fs::path> roots;
    std::error_code ec;
    for (const auto& d : fs::directory_iterator(dir, ec))
        if (d.is_directory(ec)) findManifests(d.path(), 2, roots);
    for (const auto& r : roots) {
        std::string m = readFile(r / L"manifest.json");
        size_t header = m.find("\"header\"");
        out[lower(jsonString(m, "uuid", header))] = { r, jsonArray(m, "version", header) };
    }
    return out;
}

std::wstring applyPacks(const fs::path& packsDir, const std::vector<ClientPack>& all,
                        const std::vector<ClientPack>& enabled, const Profile& profile, int* imported) {
    std::error_code ec;
    if (imported) *imported = 0;
    fs::path mojang = bedrockUsersDir() / L"Shared" / L"games" / L"com.mojang";

    // 1) import: every client pack must be in Shared\...\resource_packs (where the game's own import
    //    puts packs, and which every player's game scans). Missing or outdated ones are copied in.
    fs::path rp = mojang / L"resource_packs";
    fs::create_directories(rp, ec);
    auto have = installedPacks(rp);
    const bool combined = std::any_of(enabled.begin(), enabled.end(), [](const ClientPack& p) { return p.combined(); });
    for (const auto& p : all) {
        if ((combined || p.combined()) && std::none_of(enabled.begin(), enabled.end(), [&](const ClientPack& e) { return e.uuid == p.uuid; }))
            continue;                                                                // no need for the single packs next to the combined one
        auto it = have.find(p.uuid);
        if (it != have.end() && it->second.version == p.version) continue;          // already imported
        fs::path dst = it != have.end() ? it->second.folder : rp / (L"OldFeel_" + fs::path(p.folder).wstring());
        fs::remove_all(dst, ec);
        ec.clear();
        // a combined pack: its parts first, its own files (with the manifest) last, so a copy that broke off is done again
        for (const auto& part : p.copies) {
            if (!ec) fs::copy(packsDir / part, dst, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
            std::error_code e2;
            fs::remove(dst / L"manifest.json", e2);
        }
        if (!ec) fs::copy(packsDir / p.folder, dst, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        { std::error_code e2; fs::remove(dst / L"oldfeel_parts.txt", e2); }
        if (ec) return L"Importing pack " + fs::path(p.folder).wstring() + L" failed: " + std::wstring(ec.message().begin(), ec.message().end());
        if (imported) ++*imported;
    }

    // older client versions put their copies in development_resource_packs: remove them, so no
    // pack is installed twice
    for (const auto& d : fs::directory_iterator(mojang / L"development_resource_packs", ec)) {
        std::wstring n = d.path().filename().wstring();
        if (n.rfind(L"OldFeel_", 0) == 0) fs::remove_all(d.path(), ec);
    }

    // 2) global pack list: our enabled packs on top, every non-OldFeel entry kept as it was
    fs::path list = profile.pe / L"global_resource_packs.json";
    std::vector<Entry> old = fs::exists(list, ec) ? readGlobalList(list) : std::vector<Entry>{};
    if (fs::exists(list, ec)) fs::copy_file(list, fs::path(list) += L".oldfeel_backup", fs::copy_options::overwrite_existing, ec);

    std::set<std::string> drop = oldFeelPackIds();
    for (const auto& p : all) drop.insert(p.uuid);
    drop.insert(SKYFIX_UUID);

    std::ostringstream o;
    o << "[\n";
    bool first = true;
    auto add = [&](const std::string& raw) { o << (first ? "\t" : ",\n\t") << raw; first = false; };
    for (const auto& p : enabled)
        add("{\n\t\t\"pack_id\" : \"" + p.uuid + "\",\n\t\t\"version\" : [ " + p.version + " ]\n\t}");
    for (const auto& e : old)
        if (!drop.count(e.id)) add(e.raw);
    o << "\n]\n";

    std::ofstream f(list, std::ios::binary | std::ios::trunc);
    if (!f) return L"Can't write " + list.wstring();
    f << o.str();
    return L"";
}

// ---------------- sky fix ----------------

static void findManifests(const fs::path& dir, int depth, std::vector<fs::path>& out) {
    std::error_code ec;
    if (fs::exists(dir / L"manifest.json", ec)) { out.push_back(dir); return; }
    if (depth == 0) return;
    for (const auto& d : fs::directory_iterator(dir, ec))
        if (d.is_directory(ec)) findManifests(d.path(), depth - 1, out);
}

// A pack name for the status line: UTF-8 decoded, Minecraft colour codes (\u00a7 + one char) removed.
static std::wstring displayName(const std::string& utf8) {
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), w.data(), n);
    std::wstring out;
    for (size_t i = 0; i < w.size(); i++) {
        if (w[i] == L'\u00a7') { i++; continue; }
        out += w[i];
    }
    size_t a = out.find_first_not_of(L" !"), b = out.find_last_not_of(L' ');
    return a == std::wstring::npos ? out : out.substr(a, b - a + 1);
}

std::vector<ActivePack> activePacks(const Profile& profile) {
    fs::path shared = bedrockUsersDir() / L"Shared" / L"games" / L"com.mojang";
    std::map<std::string, Installed> installed = installedPacks(shared / L"resource_packs");
    for (auto& d : installedPacks(shared / L"development_resource_packs")) installed.insert(d);
    std::set<std::string> ours = oldFeelPackIds();
    std::vector<ActivePack> out;
    for (const auto& e : readGlobalList(profile.pe / L"global_resource_packs.json")) {
        auto it = installed.find(e.id);
        if (it == installed.end()) continue;                  // built in, or from the Marketplace
        ActivePack p;
        std::string m = readFile(it->second.folder / L"manifest.json");
        p.name = displayName(jsonString(m, "name", m.find("\"header\"")));
        if (p.name.empty() || p.name == L"pack.name") p.name = it->second.folder.filename().wstring();
        p.roots.push_back(it->second.folder);
        std::string sub = jsonString(e.raw, "subpack");
        std::error_code ec;
        fs::path sp = it->second.folder / L"subpacks" / fs::path(std::u8string(sub.begin(), sub.end()));
        if (!sub.empty() && fs::is_directory(sp, ec)) p.roots.push_back(sp);
        p.ours = ours.count(e.id) || e.id == SKYFIX_UUID;
        out.push_back(p);
    }
    return out;
}

// cubemap_<i> as .png, .jpg, .jpeg or .tga (old packs often use JPG)
static fs::path skyFace(const fs::path& dir, int i) {
    std::error_code ec;
    for (const wchar_t* ext : { L".png", L".jpg", L".jpeg", L".tga" }) {
        fs::path p = dir / (L"cubemap_" + std::to_wstring(i) + ext);
        if (fs::exists(p, ec)) return p;
    }
    return {};
}

SkyFixResult buildSkyFix(const Profile& profile, double shift) {
    SkyFixResult r;
    fs::path shared = bedrockUsersDir() / L"Shared" / L"games" / L"com.mojang";
    // pack id -> folder, over everything installed
    std::vector<fs::path> roots;
    for (const wchar_t* sub : { L"resource_packs", L"development_resource_packs" }) {
        std::error_code ec;
        for (const auto& d : fs::directory_iterator(shared / sub, ec))
            if (d.is_directory(ec)) findManifests(d.path(), 2, roots);
    }
    std::set<std::string> ours = oldFeelPackIds();
    fs::path src;
    for (const auto& e : readGlobalList(profile.pe / L"global_resource_packs.json")) {   // top = highest priority
        if (ours.count(e.id) || e.id == SKYFIX_UUID) continue;
        for (const auto& root : roots) {
            std::string m = readFile(root / L"manifest.json");
            size_t header = m.find("\"header\"");
            if (lower(jsonString(m, "uuid", header)) != e.id) continue;
            std::error_code ec;
            if (!skyFace(root / L"textures" / L"environment" / L"overworld_cubemap", 0).empty()) {
                src = root;
                std::string name = jsonString(m, "name", header);
                r.sourceName = displayName(name);
            }
            break;
        }
        if (!src.empty()) break;
    }
    if (src.empty()) return r;   // no active pack has a sky

    Cubemap in;
    fs::path cm = src / L"textures" / L"environment" / L"overworld_cubemap";
    for (int i = 0; i < 6; i++)
        if (!loadImage(skyFace(cm, i), in.face[i])) {
            r.error = L"Can't read the sky of " + r.sourceName + L" (face " + std::to_wstring(i) + L")";
            return r;
        }
    // old-engine sky packs (e.g. Luz) put four skies on every face (day / night / sunset / unused):
    // their own shader picked one by time of day. Today's engine shows the whole sheet, so keep the day sky.
    if (isFourSkySheet(in)) { takeDaySky(in); r.sheet = true; }
    int size = in.face[0].w;
    Cubemap out = reprojectSky(in, shift, FaceLayout{}, size > 2048 ? 2048 : size);

    fs::path dst = shared / L"resource_packs" / L"OldFeel_skyfix";
    std::error_code ec;
    fs::remove_all(dst, ec);
    fs::path ocm = dst / L"textures" / L"environment" / L"overworld_cubemap";
    fs::create_directories(ocm, ec);
    for (int i = 0; i < 6; i++)
        if (!savePng(ocm / (L"cubemap_" + std::to_wstring(i) + L".png"), out.face[i])) { r.error = L"Writing the fixed sky failed"; return r; }
    std::ofstream mf(dst / L"manifest.json", std::ios::binary | std::ios::trunc);
    mf << "{\n  \"format_version\": 2,\n  \"header\": {\n    \"name\": \"OldFeel Client: sky fix\",\n"
          "    \"description\": \"The active pack's sky re-drawn for today's renderer (made by the OldFeel client).\",\n"
          "    \"uuid\": \"" << SKYFIX_UUID << "\",\n    \"version\": [1, 0, 0],\n    \"min_engine_version\": [1, 20, 0]\n  },\n"
          "  \"modules\": [{ \"type\": \"resources\", \"uuid\": \"" << SKYFIX_MODULE << "\", \"version\": [1, 0, 0] }]\n}\n";
    r.pack = { "skyfix", SKYFIX_UUID, "1, 0, 0" };
    r.made = true;
    return r;
}
