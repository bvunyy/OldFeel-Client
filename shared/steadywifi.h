#pragma once
// Steady Wi-Fi (steady_wifi=1): while the game runs, Windows doesn't search for other networks in the
// background, the driver is in its low-delay (streaming) mode, and Wi-Fi power saving is off.
// What the settings were is kept in wifi_restore.txt next to the DLL and put back when it's switched
// off, or by the client once the game is gone. Never uses the Wi-Fi calls that need location permission.
#include <windows.h>
#include <filesystem>
#include <string>

struct WifiBefore {
    bool haveCard = false;  GUID card{};   long scan = 1, streaming = 0;
    bool havePower = false; GUID scheme{}; unsigned long ac = 0, dc = 0;     // 0 = no power saving
};
std::string wifiBeforeText(const WifiBefore& b);
WifiBefore parseWifiBefore(const std::string& text);

// Every few seconds from one thread. Returns a line for the log when something changed, else "".
std::string steadyWifiTick(const std::filesystem::path& dir, bool on);

// For the client: puts things back if the game left them changed. True if there was something to do.
bool restoreWifiIfGameGone(const std::filesystem::path& dir, bool gameRunning);

struct WifiInfo { bool connected = false; long rssi = 0, channel = 0; bool scanOff = false; };   // 0 = the driver doesn't say
WifiInfo wifiInfo();
