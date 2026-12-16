// Packs a folder tree into one file for embedding in the client:
//   u32 count, then per file: u16 path length, path (UTF-8, '/' separators), u32 size, bytes.
// usage: bundle <out file> <folder>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;

int main(int argc, char** argv) {
    if (argc != 3) { fprintf(stderr, "usage: bundle <out> <folder>\n"); return 1; }
    fs::path root = argv[2];
    std::vector<fs::path> files;
    for (const auto& e : fs::recursive_directory_iterator(root))
        if (e.is_regular_file()) files.push_back(e.path());
    std::ofstream out(argv[1], std::ios::binary | std::ios::trunc);
    auto u32 = [&](uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [&](uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); };
    u32((uint32_t)files.size());
    for (const auto& f : files) {
        std::u8string rel = fs::relative(f, root).generic_u8string();
        u16((uint16_t)rel.size());
        out.write(reinterpret_cast<const char*>(rel.data()), rel.size());
        std::ifstream in(f, std::ios::binary);
        std::vector<char> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        u32((uint32_t)data.size());
        out.write(data.data(), data.size());
    }
    printf("bundled %zu files from %s\n", files.size(), argv[2]);
    return out ? 0 : 1;
}
