#pragma once
#include <filesystem>
#include <string>

// ESTN shaders for any player: the client carries only OldFeel's own compiled shader code (the kit,
// built by tools/build_estn.py) and splices it into the player's own game shader files, writing
// the results to <client dir>\shaders\estn for the DLL to swap in. Per material file, every Direct3D
// shader slot must still hold exactly the game code the kit was built against; otherwise that file
// is skipped (game updated) and the game's own shader stays.

// The game's Content folder (has data\renderer\materials), or empty. Tries `hint` first, then
// X:\XboxGames\Minecraft for Windows*\Content on every drive.
std::filesystem::path findGameContent(const std::filesystem::path& hint);

// The Content folder of a running Minecraft.Windows.exe, or empty.
std::filesystem::path runningGameContent();

bool estnKitPresent();
bool skyKitPresent();

// Same, for any embedded kit (IDR_ESTN_KIT, IDR_SKY_KIT).
std::wstring prepareKit(int resourceId, const std::wstring& label, const std::filesystem::path& gameContent,
                        const std::filesystem::path& outDir, int& ready, int& total);

// Patches what can be patched. Returns a status line; ready = number of materials written,
// total = number the kit covers.
std::wstring prepareEstn(const std::filesystem::path& gameContent, const std::filesystem::path& outDir,
                         int& ready, int& total);
