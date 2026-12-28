#pragma once
#include <vector>

// Hooks the listed functions of TIMED_ZONES (frametimer_zones.h), each only once however many features
// ask: the frame timer times and counts them, Fewer effects leaves some calls out.
// Returns, per id, whether that function is hooked. One search of the game takes about a second.
std::vector<bool> hookZones(const std::vector<int>& ids);
