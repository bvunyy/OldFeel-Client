#include "sigscan.h"
#include <windows.h>
#include <vector>
#include <cstring>
#include <cstdlib>

static bool parsePattern(const char* pattern, std::vector<int>& out) {
    out.clear();
    const char* p = pattern;
    while (*p) {
        if (*p == ' ') { ++p; continue; }
        if (*p == '?') {
            out.push_back(-1);
            ++p;
            if (*p == '?') ++p;
            continue;
        }
        char* end = nullptr;
        long v = strtol(p, &end, 16);
        if (end == p || v < 0 || v > 0xFF) return false;
        out.push_back(static_cast<int>(v));
        p = end;
    }
    return !out.empty();
}

void* sigscan(const char* pattern) {
    if (!pattern || !*pattern) return nullptr;
    std::vector<int> bytes;
    if (!parsePattern(pattern, bytes)) return nullptr;

    auto base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);

    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (std::memcmp(sec->Name, ".text", 5) != 0) continue;
        uint8_t* start = base + sec->VirtualAddress;
        size_t size = sec->Misc.VirtualSize;
        size_t n = bytes.size();
        if (size < n) return nullptr;
        for (size_t off = 0; off <= size - n; ++off) {
            size_t j = 0;
            for (; j < n; ++j)
                if (bytes[j] != -1 && start[off + j] != bytes[j]) break;
            if (j == n) return start + off;
        }
    }
    return nullptr;
}

void* followRel32(void* instruction, int opcodeLen) {
    auto p = reinterpret_cast<uint8_t*>(instruction);
    int32_t rel = *reinterpret_cast<int32_t*>(p + opcodeLen);
    return p + opcodeLen + 4 + rel;
}
