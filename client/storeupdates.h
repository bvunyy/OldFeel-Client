#pragma once
#include <string>

// Microsoft Store automatic app updates (Group Policy "Turn off Automatic Download and Install of
// updates": HKLM\SOFTWARE\Policies\Microsoft\WindowsStore\AutoDownload, 2 = off, 4 = on). Machine-wide
// (all Store apps), needs admin. OldFeel remembers the value it replaced (OldFeelPrevAutoDownload) so
// turning it back on restores exactly what was there. OLDFEEL_REG_TEST=1 uses HKCU\Software\OldFeelTest
// instead, for testing without admin.

bool storeAutoUpdatesBlocked();                 // AutoDownload == 2

// Runs this exe elevated (UAC prompt) with --store-autoupdate off|on and waits. "" or an error / "cancelled".
std::wstring setStoreAutoUpdatesElevated(bool block);

// The elevated helper itself: returns the process exit code.
int storeAutoUpdateHelper(const std::wstring& mode);
