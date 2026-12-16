#pragma once
#include <windows.h>
#include <string>

// Process id of the first process with this exe name, or 0.
DWORD findProcess(const wchar_t* exeName);

// Is a module with this file name loaded in the process?
bool isModuleLoaded(DWORD pid, const wchar_t* moduleName);

// Loads dllPath into the process (LoadLibraryW via CreateRemoteThread).
// Returns an empty string on success, otherwise what went wrong.
std::wstring injectDll(DWORD pid, const std::wstring& dllPath);
