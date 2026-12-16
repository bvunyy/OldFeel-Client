#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

struct ClientPack {
    std::string folder;    // e.g. "look_118" (folder under packs\ next to the client)
    std::string uuid;      // header uuid from its manifest
    std::string version;   // "1, 1, 0"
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

// Imports every client pack that is missing (or outdated) into Shared\...\resource_packs, like the
// game's own import, removes copies older clients left in development_resource_packs, then makes
// exactly `enabled` (in that order) the top entries of the profile's global pack list, keeping every
// non-OldFeel entry. Backs the list up first. Returns "" or an error; *imported = packs copied in.
std::wstring applyPacks(const fs::path& packsDir, const std::vector<ClientPack>& all,
                        const std::vector<ClientPack>& enabled, const Profile& profile, int* imported = nullptr);

// Which client packs are currently in the profile's global pack list.
std::vector<std::string> activeClientPacks(const std::vector<ClientPack>& all, const Profile& profile);

// ---- sky fix ----
// Finds the highest-priority globally active pack with a custom sky (overworld_cubemap), re-draws
// its six faces for today's renderer (see skyfix.h) into Shared\...\resource_packs\OldFeel_skyfix, and returns that pack so applyPacks can switch it on. made = false (with no
// error) when no active pack has a sky.
struct SkyFixResult { ClientPack pack; std::wstring sourceName, error; bool made = false; bool sheet = false; };
SkyFixResult buildSkyFix(const Profile& profile, double shift);
