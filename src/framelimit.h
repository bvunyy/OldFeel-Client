#pragma once

// Holds the game to fps_cap, or to 30 FPS while it isn't the front window (bg_limit). Called from
// the Present hook after each frame; does nothing when both are off.
void frameLimit();

// Whether the game is in front, fed ten times a second. "Tabbed out" only counts once the game has been
// in front for two seconds: while it starts, the launcher is still the front window, and holding the
// game to 30 FPS then slows its loading.
struct FrontTracker {
    bool inFront = true;       // false after one second behind another window
    bool tabbedOut = false;    // behind, after really having been in use
    void feed(bool front) {
        behind_ = front ? 0 : behind_ + 1;
        ahead_ = front ? ahead_ + 1 : 0;
        if (ahead_ >= 20) used_ = true;
        inFront = behind_ < 10;
        tabbedOut = used_ && !inFront;
    }
private:
    int behind_ = 0, ahead_ = 0;
    bool used_ = false;
};

// The rate for an fps_cap setting: -1 = just under the screen's refresh rate, -2 = the refresh
// rate, 0 = no cap, otherwise the number itself. refresh = 0 while the screen isn't known yet.
inline double capRate(int setting, int refresh) {
    if (setting == -1) return refresh > 30 ? refresh - 3 : 0;
    if (setting == -2) return refresh > 0 ? refresh : 0;
    return setting >= 20 ? setting : 0;
}
