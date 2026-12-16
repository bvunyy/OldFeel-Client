#pragma once
#include <windows.h>

// Writes to OldFeel.log next to the DLL (and to the debugger output).
void logInit(HMODULE self);
void logf(const char* fmt, ...);
