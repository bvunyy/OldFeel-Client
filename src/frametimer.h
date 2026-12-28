#pragma once
#include <windows.h>
// Frame timer (frame_timer=1): measures where each frame's time goes while you play and writes
// frame_timer.txt (summary) and frame_timer.csv (one line per second) next to the DLL.
void startFrameTimer(HMODULE self);

// Zones OldFeel opens itself, around the real Present and around its own waiting (FPS cap, low latency).
enum { ZONE_PRESENT = 30, ZONE_OLDFEEL_WAIT = 31 };
