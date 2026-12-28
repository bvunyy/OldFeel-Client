#pragma once
#include <windows.h>
#include <string>

// Called from the Present hook once per frame the game shows; game = the swap chain's window.
void fpsFrame(HWND game);

// Shows one line above the counter (or on its own) for 12 seconds. Any thread.
void overlayNotice(const std::wstring& text);

// Starts the FPS counter overlay thread (shown while fps_counter=1 and the game is in front).
void startOverlay();
