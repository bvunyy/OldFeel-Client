#include "estn.h"
#include "embedded_ids.h"
#include <windows.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;

static const uint64_t MAGIC = 168942106;
static const uint64_t HASH_XOR = 0x0Fd0F00D0Fd0F00Dull;   // same as tools/shaderbuild.py

static uint64_t fnv1a64(const uint8_t* p, size_t n) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 0x100000001b3ull; }
    return h;
}

// ---------------- .material.bin reader (format 26, after tools/materialbin.py) ----------------

struct Reader {
    const uint8_t* b; size_t n, p;
    void need(size_t k) { if (p + k > n) throw std::runtime_error("truncated"); }
    uint8_t u8() { need(1); return b[p++]; }
    uint16_t u16() { need(2); uint16_t v; std::memcpy(&v, b + p, 2); p += 2; return v; }
    uint32_t u32() { need(4); uint32_t v; std::memcpy(&v, b + p, 4); p += 4; return v; }
    uint64_t u64() { need(8); uint64_t v; std::memcpy(&v, b + p, 8); p += 8; return v; }
    bool boolean() { return u8() != 0; }
    std::string str() { uint32_t k = u32(); if (k > (1u << 20)) throw std::runtime_error("bad string"); need(k); std::string s((const char*)b + p, k); p += k; return s; }
    void skip(size_t k) { need(k); p += k; }
};

// one entry of a bgfx uniform table: constants (regIndex = byte offset) and samplers (regIndex = stage)
struct Uni {
    std::string name; uint8_t type, num; uint16_t reg, cnt;
    bool operator==(const Uni& o) const { return name == o.name && type == o.type && num == o.num && reg == o.reg && cnt == o.cnt; }
};

static std::vector<Uni> readUniforms(Reader& r, uint16_t n) {
    std::vector<Uni> out;
    for (int i = 0; i < n; i++) {
        Uni u;
        uint8_t k = r.u8(); r.need(k); u.name.assign((const char*)r.b + r.p, k); r.p += k;
        u.type = r.u8(); u.num = r.u8(); u.reg = r.u16(); u.cnt = r.u16();
        out.push_back(u);
    }
    return out;
}

struct Slot {
    std::string key;          // pass|flags|stage|platform
    std::string variant;      // pass|flags|platform: its vertex and fragment shader are replaced together
    std::string stage;
    size_t hashPos;           // u64 shader hash
    size_t lenPos;            // u32 bgfx blob length, blob follows
    uint32_t blobLen;
    size_t codeLenPos;        // inside the file: u32 bytecode length, bytecode follows
    uint32_t codeLen;
    std::vector<Uni> unis;    // the game's uniform table for this shader
    bool d3d;                 // Direct3D vertex / fragment
};

static void parseBgfx(Reader& r, size_t blobEnd, Slot& s) {
    r.skip(3);                // VSH / FSH / CSH
    r.u8();                   // version
    r.u32();                  // hash
    uint16_t nu = r.u16();
    s.unis = readUniforms(r, nu);
    s.codeLenPos = r.p;
    s.codeLen = r.u32();
    r.skip(s.codeLen);
    if (r.p > blobEnd) throw std::runtime_error("bad shader blob");
}

// ---------------- DXBC / DXIL container signatures ----------------

struct SigElem {
    std::string name; uint32_t index, compType, reg;
    bool operator==(const SigElem& o) const { return name == o.name && index == o.index && compType == o.compType && reg == o.reg; }
};

// Input (ISGN / ISG1) or output (OSGN / OSG5 / OSG1) signature of a compiled shader. false if unreadable.
static bool readSignature(const uint8_t* c, size_t n, bool input, std::vector<SigElem>& out) {
    out.clear();
    if (n < 32 || std::memcmp(c, "DXBC", 4) != 0) return false;
    uint32_t chunks; std::memcpy(&chunks, c + 28, 4);
    if (32 + (size_t)chunks * 4 > n) return false;
    for (uint32_t i = 0; i < chunks; i++) {
        uint32_t off; std::memcpy(&off, c + 32 + i * 4, 4);
        if ((size_t)off + 8 > n) return false;
        const uint8_t* ch = c + off;
        uint32_t size; std::memcpy(&size, ch + 4, 4);
        const uint8_t* d = ch + 8;
        if ((size_t)off + 8 + size > n) return false;
        size_t esz; bool stream;
        if (input) {
            if (!std::memcmp(ch, "ISGN", 4)) { esz = 24; stream = false; }
            else if (!std::memcmp(ch, "ISG1", 4)) { esz = 32; stream = true; }
            else continue;
        } else {
            if (!std::memcmp(ch, "OSGN", 4)) { esz = 24; stream = false; }
            else if (!std::memcmp(ch, "OSG5", 4)) { esz = 28; stream = true; }
            else if (!std::memcmp(ch, "OSG1", 4)) { esz = 32; stream = true; }
            else continue;
        }
        if (size < 8) return false;
        uint32_t count, first; std::memcpy(&count, d, 4); std::memcpy(&first, d + 4, 4);
        if ((size_t)first + (size_t)count * esz > size) return false;
        for (uint32_t e = 0; e < count; e++) {
            const uint8_t* el = d + first + e * esz + (stream ? 4 : 0);
            uint32_t f[5]; std::memcpy(f, el, 20);        // name offset, index, system value, component type, register
            if (f[0] >= size) return false;
            SigElem s;
            for (const char* p = (const char*)d + f[0]; p < (const char*)d + size && *p; p++) s.name += (char)toupper((unsigned char)*p);
            s.index = f[1]; s.compType = f[3]; s.reg = f[4];
            out.push_back(s);
        }
        return true;
    }
    return false;
}

static bool parseMaterial(const std::vector<uint8_t>& d, std::vector<Slot>& slots, std::string& err) {
    for (int extra = 1; extra >= 0; extra--) {      // format 26.1+ has an extra u32 per buffer
        slots.clear();
        try {
            Reader r{ d.data(), d.size(), 0 };
            if (r.u64() != MAGIC || r.str() != "RenderDragon.CompiledMaterialDefinition") throw std::runtime_error("not a material");
            if (r.u64() != 26) throw std::runtime_error("unsupported material version");
            r.need(4);
            if (std::memcmp(r.b + r.p, "ENON", 4) != 0) throw std::runtime_error("encrypted material");
            r.p += 4;
            r.str();                                        // name
            if (r.boolean()) r.str();                       // parent
            for (int i = 0, c = r.u8(); i < c; i++) {       // buffers
                r.str(); r.u16(); r.u8(); r.u8(); r.boolean(); r.u8(); r.str(); r.u32(); r.u8();
                if (extra) r.u32();
                if (r.boolean()) r.u8();
                if (r.boolean()) r.str();
                if (r.boolean()) r.str();
                if (r.boolean()) { r.str(); r.u32(); }
            }
            for (int i = 0, c = r.u16(); i < c; i++) {      // uniforms
                r.str();
                uint16_t t = r.u16();
                if (t >= 2 && t <= 4) { r.u32(); if (r.boolean()) r.skip(t == 2 ? 16 : t == 3 ? 36 : 64); }
                else if (t != 5) throw std::runtime_error("bad uniform type");
            }
            for (int i = 0, c = r.u16(); i < c; i++) { r.str(); r.str(); }   // uniform overrides
            for (int pi = 0, pc = r.u16(); pi < pc; pi++) {
                std::string pass = r.str();
                r.str(); r.str();
                if (r.boolean()) r.u16();
                for (int i = 0, c = r.u16(); i < c; i++) { r.str(); for (int j = 0, k = r.u16(); j < k; j++) r.str(); }
                r.u32();
                for (int vi = 0, vc = r.u16(); vi < vc; vi++) {
                    r.boolean();
                    uint16_t nflags = r.u16(), nshaders = r.u16();
                    std::map<std::string, std::string> flags;
                    for (int i = 0; i < nflags; i++) { std::string k = r.str(); flags[k] = r.str(); }
                    std::string flagStr;
                    for (const auto& f : flags) flagStr += (flagStr.empty() ? "" : ",") + f.first + "=" + f.second;
                    for (int si = 0; si < nshaders; si++) {
                        Slot s;
                        std::string stage = r.str(), platform = r.str();
                        r.u8(); r.u8();
                        for (int i = 0, c = r.u16(); i < c; i++) {
                            r.str(); r.u8(); r.u8(); r.u8(); r.boolean();
                            if (r.boolean()) r.u8();
                            if (r.boolean()) r.u8();
                        }
                        s.key = pass + "|" + flagStr + "|" + stage + "|" + platform;
                        s.variant = pass + "|" + flagStr + "|" + platform;
                        s.stage = stage;
                        s.d3d = platform.rfind("Direct3D_", 0) == 0 && (stage == "Vertex" || stage == "Fragment");
                        s.hashPos = r.p;
                        r.u64();
                        s.lenPos = r.p;
                        s.blobLen = r.u32();
                        size_t blobEnd = r.p + s.blobLen;
                        r.need(s.blobLen);
                        parseBgfx(r, blobEnd, s);
                        r.p = blobEnd;
                        slots.push_back(s);
                    }
                }
            }
            if (r.u64() != MAGIC || r.p != d.size()) throw std::runtime_error("bad end of file");
            return true;
        } catch (const std::exception& e) {
            err = e.what();
        }
    }
    return false;
}

// ---------------- the kit ----------------

struct KitEntry { uint64_t origHash; uint32_t code; uint16_t extraCount; std::string extra; uint16_t cbSize; uint32_t table = 0xFFFFFFFF; };
struct Kit {
    std::vector<std::pair<const uint8_t*, uint32_t>> codes;
    std::vector<std::vector<Uni>> tables;                                // v4: uniform tables the kit was built against
    std::map<std::string, std::map<std::string, KitEntry>> materials;   // material -> slot key -> entry
};

static bool loadKit(Kit& kit, int resourceId = IDR_ESTN_KIT) {
    HRSRC h = FindResourceW(nullptr, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
    if (!h) return false;
    const uint8_t* d = static_cast<const uint8_t*>(LockResource(LoadResource(nullptr, h)));
    size_t n = SizeofResource(nullptr, h);
    if (!d || n < 16 || std::memcmp(d, "OFSK", 4) != 0) return false;
    try {
        Reader r{ d, n, 4 };
        uint32_t ver = r.u32();
        if (ver < 2 || ver > 4) return false;
        for (uint32_t i = 0, c = r.u32(); i < c; i++) { uint32_t k = r.u32(); r.need(k); kit.codes.push_back({ d + r.p, k }); r.p += k; }
        if (ver >= 4) {
            for (uint32_t i = 0, c = r.u32(); i < c; i++) {
                uint32_t k = r.u32(); r.need(k);
                Reader t{ d + r.p, k, 0 };
                kit.tables.push_back(readUniforms(t, t.u16()));
                if (t.p != k) return false;
                r.p += k;
            }
        }
        for (uint32_t i = 0, c = r.u32(); i < c; i++) {
            uint16_t nl = r.u16(); r.need(nl);
            std::string name((const char*)d + r.p, nl); r.p += nl;
            auto& m = kit.materials[name];
            for (uint32_t j = 0, e = r.u32(); j < e; j++) {
                uint16_t kl = r.u16(); r.need(kl);
                std::string key((const char*)d + r.p, kl); r.p += kl;
                uint64_t hsh = r.u64(); uint32_t code = r.u32();
                KitEntry ke{ hsh, code, 0, {}, 0xFFFF };
                if (ver >= 3) {                                    // uniform-table additions + constant buffer size
                    ke.extraCount = r.u16();
                    uint16_t xl = r.u16(); r.need(xl);
                    ke.extra.assign((const char*)d + r.p, xl); r.p += xl;
                    ke.cbSize = r.u16();
                }
                if (ver >= 4) { ke.table = r.u32(); if (ke.table >= kit.tables.size()) return false; }
                if (code >= kit.codes.size()) return false;
                m[key] = ke;
            }
        }
    } catch (...) { return false; }
    return !kit.materials.empty();
}

bool estnKitPresent() { Kit k; return loadKit(k); }
bool skyKitPresent() { Kit k; return loadKit(k, IDR_SKY_KIT); }

// ---------------- game folder ----------------

static bool hasMaterials(const fs::path& content) {
    std::error_code ec;
    return !content.empty() && fs::exists(content / L"data" / L"renderer" / L"materials" / L"RenderChunk.material.bin", ec);
}

fs::path findGameContent(const fs::path& hint) {
    if (hasMaterials(hint)) return hint;
    wchar_t drives[256];
    DWORD len = GetLogicalDriveStringsW(255, drives);
    for (wchar_t* d = drives; d < drives + len && *d; d += wcslen(d) + 1) {
        if (GetDriveTypeW(d) != DRIVE_FIXED) continue;
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(fs::path(d) / L"XboxGames", ec)) {
            std::wstring n = e.path().filename().wstring();
            if (n.rfind(L"Minecraft for Windows", 0) == 0 && hasMaterials(e.path() / L"Content")) return e.path() / L"Content";
        }
    }
    return {};
}

fs::path runningGameContent() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return {};
    PROCESSENTRY32W pe{ sizeof(pe) };
    fs::path out;
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        if (_wcsicmp(pe.szExeFile, L"Minecraft.Windows.exe") != 0) continue;
        if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID)) {
            wchar_t path[MAX_PATH]; DWORD sz = MAX_PATH;
            if (QueryFullProcessImageNameW(p, 0, path, &sz)) out = fs::path(path).parent_path();
            CloseHandle(p);
        }
        break;
    }
    CloseHandle(snap);
    return hasMaterials(out) ? out : fs::path();
}

// ---------------- patching ----------------

static bool readAll(const fs::path& p, std::vector<uint8_t>& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

// Test switch: OLDFEEL_KIT_IGNORE_HASH=1 sends every slot through fits(), as on another game version.
static bool ignoreHashes() {
    static const bool on = GetEnvironmentVariableW(L"OLDFEEL_KIT_IGNORE_HASH", nullptr, 0) > 0;
    return on;
}

static bool hasUniform(const std::vector<Uni>& t, const std::string& name) {
    for (const auto& u : t) if (u.name == name) return true;
    return false;
}

// Can our code for this slot run against the player's (different) game shader? The uniforms and
// samplers we were built against must sit at the same places, the vertex inputs we read must be fed,
// and the fragment outputs must match. cbSize gets the constant buffer size to write (0xFFFF: keep).
static bool fits(const Kit& kit, const KitEntry& ke, const Slot& s, const std::vector<uint8_t>& d, uint16_t& cbSize) {
    cbSize = 0xFFFF;
    if (ke.table == 0xFFFFFFFF) return false;                  // kit without tables: exact matches only
    for (const auto& u : kit.tables[ke.table])
        if (std::find(s.unis.begin(), s.unis.end(), u) == s.unis.end()) return false;

    if (ke.extraCount) {                                       // our added uniforms go after the game's constants
        uint32_t end = 0;
        for (const auto& u : s.unis) {
            uint8_t t = u.type & 0x0F;
            if (t >= 2 && t <= 4) end = (std::max)(end, (uint32_t)u.reg + 16u * (std::max<uint16_t>)(u.cnt, 1));
        }
        Reader x{ (const uint8_t*)ke.extra.data(), ke.extra.size(), 0 };
        try {
            for (const auto& u : readUniforms(x, ke.extraCount))
                if (hasUniform(s.unis, u.name) || u.reg < end) return false;
        } catch (...) { return false; }
        size_t blobEnd = s.lenPos + 4 + s.blobLen, tailStart = s.codeLenPos + 4 + s.codeLen;
        uint16_t gameCb = 0;
        if (blobEnd - tailStart >= 2) std::memcpy(&gameCb, d.data() + blobEnd - 2, 2);
        cbSize = (std::max)(ke.cbSize, gameCb);
    }

    const auto& code = kit.codes[ke.code];
    const uint8_t* game = d.data() + s.codeLenPos + 4;
    std::vector<SigElem> ours, theirs;
    if (s.stage == "Vertex") {
        if (!readSignature(code.first, code.second, true, ours) || !readSignature(game, s.codeLen, true, theirs)) return false;
        for (const auto& e : ours) {                           // fed by semantic, the register doesn't matter
            bool found = false;
            for (const auto& g : theirs) if (g.name == e.name && g.index == e.index && g.compType == e.compType) { found = true; break; }
            if (!found) return false;
        }
    } else {
        if (!readSignature(code.first, code.second, false, ours) || !readSignature(game, s.codeLen, false, theirs)) return false;
        if (ours.size() != theirs.size()) return false;
        for (const auto& e : ours)
            if (std::find(theirs.begin(), theirs.end(), e) == theirs.end()) return false;
    }
    return true;
}

std::wstring prepareEstn(const fs::path& gameContent, const fs::path& outDir, int& ready, int& total) {
    return prepareKit(IDR_ESTN_KIT, L"ESTN shaders", gameContent, outDir, ready, total);
}

std::wstring prepareKit(int resourceId, const std::wstring& label, const fs::path& gameContent, const fs::path& outDir,
                        int& ready, int& total) {
    ready = total = 0;
    Kit kit;
    if (!loadKit(kit, resourceId)) return L"This client has no " + label + L" built in.";
    std::error_code ec;
    fs::create_directories(outDir, ec);
    fs::path mats = gameContent / L"data" / L"renderer" / L"materials";
    std::wstring skipped;
    int stockVariants = 0, allVariants = 0;

    for (const auto& [name, entries] : kit.materials) {
        total++;
        std::wstring wname(name.begin(), name.end());
        fs::path out = outDir / (wname + L".material.bin");
        auto skip = [&](const std::wstring& why) {
            fs::remove(out, ec);
            fs::remove(fs::path(out) += L".src", ec);
            skipped += (skipped.empty() ? L"" : L", ") + wname + L" (" + why + L")";
        };
        std::vector<uint8_t> d;
        if (!readAll(mats / (wname + L".material.bin"), d)) { skip(L"not found"); continue; }
        std::vector<Slot> slots;
        std::string err;
        if (!parseMaterial(d, slots, err)) { skip(L"unreadable"); continue; }

        // A slot takes our code when it holds exactly the game code the kit was built against, or (another
        // game version) when everything our code relies on is unchanged. A variant's vertex and fragment
        // shader go together; variants that don't fit keep the game's own shaders.
        std::map<std::string, bool> variantOk;
        std::map<const Slot*, uint16_t> cbSizes;
        for (const auto& s : slots) {
            if (!s.d3d) continue;
            auto it = entries.find(s.key);
            uint16_t cb = 0xFFFF;
            bool ok = it != entries.end() &&
                      (fnv1a64(d.data() + s.codeLenPos + 4, s.codeLen) == it->second.origHash && !ignoreHashes() &&
                       (it->second.table == 0xFFFFFFFF || s.unis == kit.tables[it->second.table])
                           ? (cb = it->second.cbSize, true)
                           : fits(kit, it->second, s, d, cb));
            cbSizes[&s] = cb;
            auto v = variantOk.find(s.variant);
            variantOk[s.variant] = ok && (v == variantOk.end() || v->second);
        }
        int variants = 0, used = 0;
        for (const auto& v : variantOk) { variants++; if (v.second) used++; }
        if (!used) { skip(L"made for a different game version"); continue; }

        std::vector<uint8_t> o;
        o.reserve(d.size() + d.size() / 2);
        size_t pos = 0;
        for (const auto& s : slots) {
            if (!s.d3d || !variantOk[s.variant]) continue;
            const KitEntry& ke = entries.at(s.key);
            const uint16_t cbSize = cbSizes[&s];
            const auto& code = kit.codes[ke.code];
            o.insert(o.end(), d.begin() + pos, d.begin() + s.hashPos);
            uint64_t h; std::memcpy(&h, d.data() + s.hashPos, 8); h ^= HASH_XOR;
            o.insert(o.end(), (uint8_t*)&h, (uint8_t*)&h + 8);
            size_t blobStart = s.lenPos + 4;
            size_t headLen = s.codeLenPos - blobStart;                    // bgfx header + uniform table (the player's own)
            size_t tailStart = s.codeLenPos + 4 + s.codeLen, blobEnd = blobStart + s.blobLen;
            uint32_t newBlob = (uint32_t)(headLen + ke.extra.size() + 4 + code.second + (blobEnd - tailStart));
            o.insert(o.end(), (uint8_t*)&newBlob, (uint8_t*)&newBlob + 4);
            size_t headAt = o.size();
            o.insert(o.end(), d.begin() + blobStart, d.begin() + s.codeLenPos);
            if (ke.extraCount) {                                  // append to the uniform table (count at +8)
                uint16_t cnt; std::memcpy(&cnt, &o[headAt + 8], 2); cnt += ke.extraCount; std::memcpy(&o[headAt + 8], &cnt, 2);
                o.insert(o.end(), ke.extra.begin(), ke.extra.end());
            }
            uint32_t cl = code.second;
            o.insert(o.end(), (uint8_t*)&cl, (uint8_t*)&cl + 4);
            o.insert(o.end(), code.first, code.first + code.second);
            size_t tailAt = o.size();
            o.insert(o.end(), d.begin() + tailStart, d.begin() + blobEnd);
            if (cbSize != 0xFFFF && o.size() - tailAt >= 2)       // constant buffer size: last u16 of the tail
                std::memcpy(&o[o.size() - 2], &cbSize, 2);
            pos = blobEnd;
        }
        o.insert(o.end(), d.begin() + pos, d.end());

        std::vector<Slot> check;                                          // the result must parse again
        if (!parseMaterial(o, check, err) || check.size() != slots.size()) { skip(L"patch failed"); continue; }
        std::ofstream f(out, std::ios::binary | std::ios::trunc);
        f.write((const char*)o.data(), o.size());
        std::ofstream src(fs::path(out) += L".src", std::ios::trunc);    // the DLL checks the game file still matches
        char line[64];
        snprintf(line, sizeof(line), "%016llx %zu\n", (unsigned long long)fnv1a64(d.data(), d.size()), d.size());
        src << line;
        if (f && src) { ready++; stockVariants += variants - used; allVariants += variants; }
        else skip(L"couldn't write");
    }
    std::wstring partial = stockVariants
        ? L" " + std::to_wstring(stockVariants) + L" of " + std::to_wstring(allVariants) +
          L" shader variants kept the game's own (different game version)."
        : L"";
    if (ready == total) return label + L" ready (" + std::to_wstring(ready) + L" file" + (ready == 1 ? L"" : L"s") + L"). They apply on the next game start." + partial;
    return label + L": " + std::to_wstring(ready) + L" of " + std::to_wstring(total) + L" ready; kept the game's for " + skipped +
           (ready < total ? L". A newer OldFeel client is needed for those." : L".") + partial;
}
