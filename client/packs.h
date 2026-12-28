#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

struct ClientPack {
    std::string folder;    // e.g. "look_118" (folder under packs\ next to the client)
    std::string uuid;      // header uuid from its manifest
    std::string version;   // "1, 1, 0"
    // Combined packs only (oldfeel_parts.txt): packs whose files are added on install, and packs merged in.
    std::vector<std::string> copies, merged;
    bool combined() const { return !copies.empty() || !merged.empty(); }
};

struct Profile {
    std::wstring id;       // folder name under Users\ (an account id, or Shared)
    fs::path pe;           // ...\games\com.mojang\minecraftpe
    fs::file_time_type lastUsed;
};

// Minecraft Bedrock (GDK) user data: %APPDATA%\Minecraft Bedrock\Users
fs::path bedrockUsersDir();

// Profiles with an options.txt, most recently used first.
std::vector<Profile> listProfiles();

// The client's packs (packs\<folder>\manifest.json next to the exe).
std::vector<ClientPack> loadClientPacks(const fs::path& packsDir);

// Imports every single client pack (or, with a combined one enabled, just the enabled ones) that is missing (or outdated) into Shared\...\resource_packs, like the
// game's own import, removes copies older clients left in development_resource_packs, then makes
// exactly `enabled` (in that order) the top entries of the profile's global pack list, keeping every
// non-OldFeel entry. Backs the list up first. Returns "" or an error; *imported = packs copied in.
std::wstring applyPacks(const fs::path& packsDir, const std::vector<ClientPack>& all,
                        const std::vector<ClientPack>& enabled, const Profile& profile, int* imported = nullptr);

// Swaps the five 1.16 / 1.18 packs for the one combined pack (its place: the topmost of the five) when all
// of them are in the list; otherwise returns the list as it is.
std::vector<ClientPack> combinePacks(const std::vector<ClientPack>& all, const std::vector<ClientPack>& enabled);

// Which client packs are currently in the profile's global pack list; a combined pack counts as its parts.
std::vector<std::string> activeClientPacks(const std::vector<ClientPack>& all, const Profile& profile);

// Every pack that is on in the profile and installed as a folder, top first. roots = the pack folder,
// then the chosen sub-pack's folder if it has one. ours = made by OldFeel.
struct ActivePack { std::wstring name; std::vector<fs::path> roots; bool ours = false; };
std::vector<ActivePack> activePacks(const Profile& profile);

// ---- sky fix ----
// Finds the highest-priority globally active pack with a custom sky (overworld_cubemap), re-draws
// its six faces for today's renderer (see skyfix.h) into Shared\...\resource_packs\OldFeel_skyfix, and returns that pack so applyPacks can switch it on. made = false (with no
// error) when no active pack has a sky.
struct SkyFixResult { ClientPack pack; std::wstring sourceName, error; bool made = false; bool sheet = false; };
SkyFixResult buildSkyFix(const Profile& profile, double shift);
