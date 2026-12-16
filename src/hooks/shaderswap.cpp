// Shader swap: when the game opens data\renderer\materials\<Name>.material.bin, hand it
// <dll dir>\shaders\<set>\<Name>.material.bin instead if that file exists. The game's own files are
// never changed. Every material open is logged, so OldFeel.log shows what was swapped and whether
// the game had already loaded its materials before the DLL arrived.

#include <windows.h>
#include <MinHook.h>
#include <string>
#include <set>
#include <mutex>
#include <cstdio>
#include <cstdint>
#include "../config.h"
#include "../log.h"
#include "hooks.h"

using CreateFileW_t = HANDLE(WINAPI*)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using CreateFile2_t = HANDLE(WINAPI*)(LPCWSTR, DWORD, DWORD, DWORD, LPCREATEFILE2_EXTENDED_PARAMETERS);
static CreateFileW_t oCreateFileW = nullptr;
static CreateFile2_t oCreateFile2 = nullptr;

// Shader sets: ESTN (config shaders=1, folder shaders\<shaders_set>) and the sky fix (sky_shader=1,
// folder shaders\sky). The first enabled set that has a material wins.
struct ShaderSet { const bool* enabled; std::wstring dir; std::set<std::wstring> available; std::string label; };
static ShaderSet g_sets[2];
static std::mutex g_logMx;
static std::set<std::wstring> g_logged;

static uint64_t fnv1a64File(const std::wstring& path, uint64_t& size) {
    uint64_t h = 0xcbf29ce484222325ull;
    size = 0;
    HANDLE f = oCreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return 0;
    static thread_local unsigned char buf[1 << 16];
    DWORD n = 0;
    while (ReadFile(f, buf, sizeof(buf), &n, nullptr) && n) {
        for (DWORD i = 0; i < n; i++) { h ^= buf[i]; h *= 0x100000001b3ull; }
        size += n;
    }
    CloseHandle(f);
    return h;
}

// The replacement was built from one exact game file (recorded in <name>.src). After a game update
// the original changes and so may its interface: then the game's own shader is kept.
static bool builtFromThis(const std::wstring& original, const std::wstring& dir, const std::wstring& name) {
    static std::mutex mx;
    static std::set<std::wstring> ok, bad;
    std::lock_guard<std::mutex> lk(mx);
    std::wstring id = dir + name;
    if (ok.count(id)) return true;
    if (bad.count(id)) return false;
    FILE* f = _wfopen((dir + name + L".src").c_str(), L"r");
    unsigned long long want = 0, wantSize = 0;
    bool have = f && fscanf(f, "%llx %llu", &want, &wantSize) == 2;
    if (f) fclose(f);
    uint64_t size = 0, got = fnv1a64File(original, size);
    bool match = have && got == want && size == wantSize;
    (match ? ok : bad).insert(id);
    if (!match) logf("shaders: %ls was made for another game version: keeping the game's (the client re-makes it on Play)", name.c_str());
    return match;
}

static std::wstring lower(std::wstring s) { for (auto& c : s) c = (wchar_t)towlower(c); return s; }

// Returns the replacement path, or empty to open the original.
static std::wstring redirect(LPCWSTR path) {
    if (!path) return {};
    size_t n = wcslen(path);
    if (n < 13 || _wcsicmp(path + n - 13, L".material.bin") != 0) return {};
    std::wstring p = lower(path);
    for (auto& c : p) if (c == L'/') c = L'\\';
    if (p.find(L"\\renderer\\materials\\") == std::wstring::npos) return {};
    std::wstring name = p.substr(p.find_last_of(L'\\') + 1);
    const ShaderSet* use = nullptr;
    for (const auto& set : g_sets)
        if (*set.enabled && set.available.count(name) && builtFromThis(path, set.dir, name)) { use = &set; break; }
    {
        std::lock_guard<std::mutex> lk(g_logMx);
        if (g_logged.insert(name).second) logf("material open: %ls%s%s", name.c_str(), use ? "  -> OldFeel " : "", use ? use->label.c_str() : "");
    }
    return use ? use->dir + name : std::wstring();
}

static HANDLE WINAPI hkCreateFileW(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags, HANDLE tmpl) {
    std::wstring r = redirect(path);
    return oCreateFileW(r.empty() ? path : r.c_str(), access, share, sa, disp, flags, tmpl);
}

static HANDLE WINAPI hkCreateFile2(LPCWSTR path, DWORD access, DWORD share, DWORD disp, LPCREATEFILE2_EXTENDED_PARAMETERS ext) {
    std::wstring r = redirect(path);
    return oCreateFile2(r.empty() ? path : r.c_str(), access, share, disp, ext);
}

int installShaderSwap(HMODULE self) {
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(self, buf, MAX_PATH);
    std::wstring base(buf);
    base = base.substr(0, base.find_last_of(L"\\/") + 1);
    std::wstring estn(g_cfg.shadersSet.begin(), g_cfg.shadersSet.end());
    g_sets[0] = { &g_cfg.shaders, base + L"shaders\\" + estn + L"\\", {}, g_cfg.shadersSet + " shaders" };
    g_sets[1] = { &g_cfg.skyShader, base + L"shaders\\sky\\", {}, "sky shader" };
    for (auto& set : g_sets) {
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((set.dir + L"*.material.bin").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do set.available.insert(lower(fd.cFileName)); while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        logf("%s: %s, %zu material(s)", set.label.c_str(), *set.enabled ? "on" : "off", set.available.size());
    }

    int ok = 0;
    if (MH_CreateHookApi(L"kernelbase", "CreateFileW", hkCreateFileW, reinterpret_cast<void**>(&oCreateFileW)) == MH_OK) ok++;
    if (MH_CreateHookApi(L"kernelbase", "CreateFile2", hkCreateFile2, reinterpret_cast<void**>(&oCreateFile2)) == MH_OK) ok++;
    return ok;
}
