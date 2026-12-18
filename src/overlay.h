#pragma once
#include <windows.h>

// Called from the Present hook once per frame the game shows; game = the swap chain's window.
void fpsFrame(HWND game);

// Starts the FPS counter overlay thread (shown while fps_counter=1 and the game is in front).
void startOverlay();
