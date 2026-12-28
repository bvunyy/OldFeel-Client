#pragma once
#include <windows.h>
// Starts the watcher thread; it only takes readings while pc_watch=1 and the game is in front.
void startPcWatch(HMODULE self);
