#pragma once
#include <windows.h>

// Everything about the screen the game is on. displayTick runs on the overlay's own thread ten times a
// second: it keeps the refresh rate and "is the game in front" up to date, and switches the screen
// to play_resolution while the game runs.
void displayInit(HMODULE self);
void displayTick(HWND gameRoot);

int  screenRefresh();     // Hz of the game's screen, 0 until known
bool gameInFront();       // false once the game has been behind another window for a second
bool gameTabbedOut();     // the same, but never while the game is still starting (see FrontTracker)
