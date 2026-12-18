#pragma once
#include <filesystem>
#include <string>

// Game Bar capture (background recording + capture hooks): HKCU values, no admin needed.
bool gameBarCaptureOff();                               // true when OldFeel's "off" state is in place
std::string turnGameBarCaptureOff();                    // returns the previous values to keep ("a,b,c", -1 = missing)
void restoreGameBarCapture(const std::string& prev);    // puts back what turnGameBarCaptureOff returned

bool windowsGameModeOn();                               // Settings > Gaming > Game Mode

// The DLL switches to "Best performance" power mode while the game runs and leaves the previous mode
// in power_restore.txt next to it; once the game is gone this puts that mode back. Returns true if
// it restored something.
bool restorePowerModeIfGameGone(const std::filesystem::path& dir, bool gameRunning);
