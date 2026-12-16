#include "log.h"
#include <cstdio>
#include <cstdarg>
#include <string>
#include <share.h>

static FILE* g_log = nullptr;

void logInit(HMODULE self) {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(self, path, MAX_PATH);
    std::wstring p(path);
    p = p.substr(0, p.find_last_of(L"\\/") + 1) + L"OldFeel.log";
    g_log = _wfsopen(p.c_str(), L"w", _SH_DENYNO); // shared, so the log can be read while the game runs
}

void logf(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    OutputDebugStringA(buf);
    OutputDebugStringA("\n");
    if (g_log) { fprintf(g_log, "%s\n", buf); fflush(g_log); }
}
