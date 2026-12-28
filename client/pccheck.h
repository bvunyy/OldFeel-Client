#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include "packs.h"

// One line of the PC check. Good = fine, Warn = worth fixing, Info = nothing to judge yet.
struct Finding { enum Level { Good, Warn, Info } level; std::wstring text; };

// Active texture packs with very large block textures (128x and up) or sky images (2048 px and up).
std::vector<Finding> checkPacks(const Profile& profile);

// Overlay and recording programs that have hooked into the running game (pid 0 = not running).
std::vector<Finding> checkOverlays(unsigned long pid, const std::filesystem::path& clientDir);

// What the DLL's watcher saw last time (pc_watch.txt next to it).
std::vector<Finding> checkWatcher(const std::filesystem::path& dir, bool watcherOn);

// Mouse polling rate from raw input timestamps (seconds), fed while the mouse moves.
class PollingMeter {
public:
    void event(double t);
    int rate() const { return best_; }    // 125, 250, 500, 1000, 2000, 4000, 8000; 0 = not measured yet
private:
    double start_ = -1, last_ = -1;
    int count_ = 0, best_ = 0;
};
Finding checkMouse(int pollingRate);

// Width and height of a png / jpg / tga without decoding it; false if it isn't one (or is encrypted).
bool imageSize(const std::filesystem::path& file, int& w, int& h);
