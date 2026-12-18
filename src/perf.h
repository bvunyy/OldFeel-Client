#pragma once
#include <windows.h>

void perfInit(HMODULE self);   // applies perf_boost / perf_power from config.ini
void perfTick();               // re-applies after a config.ini change (called from the Present hook)
