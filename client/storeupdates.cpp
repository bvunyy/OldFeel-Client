#include "storeupdates.h"
#include <windows.h>
#include <shellapi.h>

static const DWORD NONE = 0xFFFFFFFF;   // "there was no value"

static bool testMode() {
    wchar_t v[8];
    return GetEnvironmentVariableW(L"OLDFEEL_REG_TEST", v, 8) > 0;
}
static HKEY root() { return testMode() ? HKEY_CURRENT_USER : HKEY_LOCAL_MACHINE; }
static const wchar_t* keyPath() { return testMode() ? L"Software\\OldFeelTest\\WindowsStore" : L"SOFTWARE\\Policies\\Microsoft\\WindowsStore"; }

static DWORD readDword(const wchar_t* name) {
    DWORD v = 0, size = sizeof(v), type = 0;
    if (RegGetValueW(root(), keyPath(), name, RRF_RT_REG_DWORD, &type, &v, &size) != ERROR_SUCCESS) return NONE;
    return v;
}

bool storeAutoUpdatesBlocked() { return readDword(L"AutoDownload") == 2; }

int storeAutoUpdateHelper(const std::wstring& mode) {
    HKEY k;
    if (RegCreateKeyExW(root(), keyPath(), 0, nullptr, 0, KEY_READ | KEY_WRITE, nullptr, &k, nullptr) != ERROR_SUCCESS) return 2;
    int rc = 0;
    if (mode == L"off") {
        DWORD cur = readDword(L"AutoDownload");
        if (readDword(L"OldFeelPrevAutoDownload") == NONE && cur != 2)   // remember what we replace, once
            RegSetValueExW(k, L"OldFeelPrevAutoDownload", 0, REG_DWORD, (const BYTE*)&cur, sizeof(cur));
        DWORD off = 2;
        if (RegSetValueExW(k, L"AutoDownload", 0, REG_DWORD, (const BYTE*)&off, sizeof(off)) != ERROR_SUCCESS) rc = 3;
    } else if (mode == L"on") {
        DWORD prev = readDword(L"OldFeelPrevAutoDownload");
        if (prev == NONE || prev == 2) {                 // OldFeel set it from nothing (or don't know): remove the policy
            LONG r = RegDeleteValueW(k, L"AutoDownload");
            if (r != ERROR_SUCCESS && r != ERROR_FILE_NOT_FOUND) rc = 3;
        } else if (RegSetValueExW(k, L"AutoDownload", 0, REG_DWORD, (const BYTE*)&prev, sizeof(prev)) != ERROR_SUCCESS) rc = 3;
        RegDeleteValueW(k, L"OldFeelPrevAutoDownload");
    } else rc = 1;
    RegCloseKey(k);
    return rc;
}

std::wstring setStoreAutoUpdatesElevated(bool block) {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring params = std::wstring(L"--store-autoupdate ") + (block ? L"off" : L"on");
    SHELLEXECUTEINFOW sei{ sizeof(sei) };
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = testMode() ? L"open" : L"runas";      // runas = Windows' admin prompt
    sei.lpFile = exe;
    sei.lpParameters = params.c_str();
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) return GetLastError() == ERROR_CANCELLED ? L"cancelled" : L"couldn't start the admin helper";
    WaitForSingleObject(sei.hProcess, 15000);
    DWORD code = 1;
    GetExitCodeProcess(sei.hProcess, &code);
    CloseHandle(sei.hProcess);
    if (code != 0) return L"the change failed (code " + std::to_wstring(code) + L")";
    return L"";
}
