// OldFeelLauncher: console fallback for the client. Waits for Minecraft to be running, then
// loads OldFeel.dll into it. Usage: OldFeelLauncher.exe [process name]  (default Minecraft.Windows.exe)
// OldFeel.dll must sit next to this exe.

#include <windows.h>
#include <cstdio>
#include <string>
#include "../shared/inject.h"

int wmain(int argc, wchar_t** argv) {
    const wchar_t* target = argc > 1 ? argv[1] : L"Minecraft.Windows.exe";

    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dll(exe);
    dll = dll.substr(0, dll.find_last_of(L"\\/") + 1) + L"OldFeel.dll";

    wprintf(L"Waiting for %s ... (start the game)\n", target);
    DWORD pid = 0;
    while (!(pid = findProcess(target))) Sleep(500);
    if (isModuleLoaded(pid, L"OldFeel.dll")) { wprintf(L"OldFeel is already loaded in PID %lu.\n", pid); return 0; }
    Sleep(3000);   // let the game finish loading its modules

    std::wstring err = injectDll(pid, dll);
    if (!err.empty()) { wprintf(L"%s\n", err.c_str()); return 1; }
    wprintf(L"OldFeel injected into PID %lu. Check OldFeel.log next to the DLL.\n", pid);
    return 0;
}
