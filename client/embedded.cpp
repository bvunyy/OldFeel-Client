#include "embedded.h"
#include "embedded_ids.h"
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <set>
#include <vector>

namespace fs = std::filesystem;

static bool resource(int id, const uint8_t*& data, size_t& size) {
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!r) return false;
    HGLOBAL g = LoadResource(nullptr, r);
    if (!g) return false;
    data = static_cast<const uint8_t*>(LockResource(g));
    size = SizeofResource(nullptr, r);
    return data != nullptr;
}

enum class Put { Same, Written, Failed };

// Writes the file only if it is missing or its bytes differ; replaces via a temp file.
static Put putFile(const fs::path& path, const uint8_t* data, size_t size) {
    std::error_code ec;
    if (fs::exists(path, ec) && fs::file_size(path, ec) == size) {
        std::ifstream in(path, std::ios::binary);
        std::vector<char> cur(size);
        if (in.read(cur.data(), size) && std::memcmp(cur.data(), data, size) == 0) return Put::Same;
    }
    fs::create_directories(path.parent_path(), ec);
    fs::path tmp = path;
    tmp += L".new";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out.write(reinterpret_cast<const char*>(data), size)) return Put::Failed;
    }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {   // e.g. DLL loaded in the game
        fs::remove(tmp, ec);
        return Put::Failed;
    }
    return Put::Written;
}

std::wstring unpackEmbedded(const fs::path& dir) {
    std::wstring note;
    const uint8_t* d; size_t n;

    if (resource(IDR_OLDFEEL_DLL, d, n)) {
        Put r = putFile(dir / L"OldFeel.dll", d, n);
        if (r == Put::Written) note += L"Installed OldFeel.dll. ";
        else if (r == Put::Failed && !fs::exists(dir / L"OldFeel.dll")) note += L"Couldn't write OldFeel.dll next to the client. ";
    }

    if (resource(IDR_OLDFEEL_PACKS, d, n) && n >= 4) {
        size_t p = 0, written = 0, failed = 0;
        std::set<fs::path> shipped, folders;
        auto u32 = [&](uint32_t& v) { if (p + 4 > n) return false; std::memcpy(&v, d + p, 4); p += 4; return true; };
        auto u16 = [&](uint16_t& v) { if (p + 2 > n) return false; std::memcpy(&v, d + p, 2); p += 2; return true; };
        uint32_t count = 0;
        u32(count);
        for (uint32_t i = 0; i < count; i++) {
            uint16_t len; uint32_t size;
            if (!u16(len) || p + len > n) break;
            std::u8string rel(reinterpret_cast<const char8_t*>(d + p), len);
            p += len;
            if (!u32(size) || p + size > n) break;
            fs::path rp(rel);
            if (rp.is_absolute() || rel.find(u8"..") != std::u8string::npos) { p += size; continue; }
            shipped.insert((dir / L"packs" / rp).lexically_normal());
            folders.insert(*rp.begin());
            Put r = putFile(dir / L"packs" / rp, d + p, size);
            p += size;
            if (r == Put::Written) written++;
            else if (r == Put::Failed) failed++;
        }
        // files an older version had in these packs (e.g. the armour in the 1.18 look) would be installed again
        if (shipped.size() == count)
            for (const auto& name : folders) {
                std::error_code ec;
                std::vector<fs::path> old;
                for (const auto& f : fs::recursive_directory_iterator(dir / L"packs" / name, ec))
                    if (f.is_regular_file(ec) && !shipped.count(f.path().lexically_normal())) old.push_back(f.path());
                for (const auto& f : old) fs::remove(f, ec);
            }
        if (written) note += L"Installed " + std::to_wstring(written) + L" pack file(s). ";
        if (failed) note += std::to_wstring(failed) + L" pack file(s) couldn't be written. ";
    }
    return note;
}
