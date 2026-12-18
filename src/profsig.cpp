#include "profsig.h"
#include <cstring>

namespace {

struct Section { uint8_t* start; size_t size; };

bool section(HMODULE mod, const char* name, Section& out) {
    auto base = reinterpret_cast<uint8_t*>(mod);
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    auto s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, s++) {
        if (strncmp(reinterpret_cast<const char*>(s->Name), name, 8) == 0) {
            out.start = base + s->VirtualAddress;
            out.size = s->Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

uint8_t* findBytes(const Section& s, const void* pat, size_t n) {
    const uint8_t* p = static_cast<const uint8_t*>(pat);
    for (size_t i = 0; i + n <= s.size; i++)
        if (s.start[i] == p[0] && memcmp(s.start + i, p, n) == 0) return s.start + i;
    return nullptr;
}

// start of the function containing `addr`, following chained unwind info to the primary entry
uint8_t* functionStart(uint8_t* addr) {
    DWORD64 imageBase = 0;
    PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(addr), &imageBase, nullptr);
    for (int k = 0; f && k < 8; k++) {
        auto ui = reinterpret_cast<uint8_t*>(imageBase + (f->UnwindData & ~1u));
        if (!((ui[0] >> 3) & 4)) break;                        // UNW_FLAG_CHAININFO
        int count = ui[2];
        f = reinterpret_cast<PRUNTIME_FUNCTION>(ui + 4 + ((count + 1) & ~1) * 2);
    }
    return f ? reinterpret_cast<uint8_t*>(imageBase + f->BeginAddress) : nullptr;
}

// function whose profiler zone record points at this signature string
uint8_t* findByProfilerSignatureImpl(HMODULE mod, const char* sig) {
    Section rdata{}, text{};
    if (!section(mod, ".rdata", rdata) || !section(mod, ".text", text)) return nullptr;
    uint8_t* str = findBytes(rdata, sig, strlen(sig) + 1);
    if (!str) return nullptr;
    uint64_t v = reinterpret_cast<uint64_t>(str);
    uint8_t* ptr = findBytes(rdata, &v, sizeof(v));
    if (!ptr) return nullptr;
    uint8_t* record = ptr - 8;                                 // record: file, function, line
    for (size_t i = 2; i + 4 <= text.size; i++) {
        if ((text.start[i - 1] & 0xC7) != 0x05) continue;        // modrm [rip+disp32]
        int32_t disp;
        memcpy(&disp, text.start + i, 4);
        if (text.start + i + 4 + disp != record) continue;
        uint8_t op = text.start[i - 2];
        if (op != 0x8D && op != 0x8B) continue;                  // lea / mov
        return functionStart(text.start + i);
    }
    return nullptr;
}

} // namespace

uint8_t* findByProfilerSignature(HMODULE mod, const char* signature) { return findByProfilerSignatureImpl(mod, signature); }
