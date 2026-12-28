#pragma once
#include <windows.h>
#include <string>
// Steady Wi-Fi (steady_wifi) and the in-game ping line (net_counter). Both live.
void startNetWatch(HMODULE self);
std::wstring netCounterLine();      // "" while it's off
