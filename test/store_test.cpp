// Tests the Store auto-update switch against HKCU\Software\OldFeelTest\WindowsStore (OLDFEEL_REG_TEST),
// through the same helper-process route the client uses. Never touches the real policy.
#include <windows.h>
#include <cstdio>
#include <string>
#include "../client/storeupdates.h"

static DWORD val(const wchar_t* name) {
    DWORD v = 0, size = sizeof(v);
    return RegGetValueW(HKEY_CURRENT_USER, L"Software\\OldFeelTest\\WindowsStore", name, RRF_RT_REG_DWORD, nullptr, &v, &size) == ERROR_SUCCESS ? v : 0xFFFFFFFF;
}
static void show(const char* step) {
    printf("%-34s AutoDownload=%-10d prev=%-10d blocked=%d\n", step, (int)val(L"AutoDownload"), (int)val(L"OldFeelPrevAutoDownload"), storeAutoUpdatesBlocked());
}

int wmain(int argc, wchar_t** argv) {
    if (argc >= 3 && wcscmp(argv[1], L"--store-autoupdate") == 0) return storeAutoUpdateHelper(argv[2]);
    SetEnvironmentVariableW(L"OLDFEEL_REG_TEST", L"1");
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\OldFeelTest");
    int fails = 0;
    auto expect = [&](bool ok, const char* what) { if (!ok) { printf("  FAIL: %s\n", what); fails++; } };

    show("1) no policy at start");
    std::wstring e = setStoreAutoUpdatesElevated(true);  show("   block");
    expect(e.empty() && val(L"AutoDownload") == 2 && val(L"OldFeelPrevAutoDownload") == 0xFFFFFFFF, "block from nothing");
    setStoreAutoUpdatesElevated(true);                    show("   block again (no double save)");
    expect(val(L"OldFeelPrevAutoDownload") == 0xFFFFFFFF, "previous value kept once");
    e = setStoreAutoUpdatesElevated(false);              show("   unblock");
    expect(e.empty() && val(L"AutoDownload") == 0xFFFFFFFF && val(L"OldFeelPrevAutoDownload") == 0xFFFFFFFF, "back to no policy");

    HKEY k; RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\OldFeelTest\\WindowsStore", 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr);
    DWORD four = 4; RegSetValueExW(k, L"AutoDownload", 0, REG_DWORD, (const BYTE*)&four, 4); RegCloseKey(k);
    show("2) user had AutoDownload=4");
    setStoreAutoUpdatesElevated(true);                    show("   block");
    expect(val(L"AutoDownload") == 2 && val(L"OldFeelPrevAutoDownload") == 4, "block remembers 4");
    setStoreAutoUpdatesElevated(false);                   show("   unblock");
    expect(val(L"AutoDownload") == 4 && val(L"OldFeelPrevAutoDownload") == 0xFFFFFFFF, "4 restored");

    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\OldFeelTest");
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails;
}
