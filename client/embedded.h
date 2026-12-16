#pragma once
#include <filesystem>
#include <string>

// OldFeelClient.exe carries OldFeel.dll and the packs. On start, unpacks next to the exe whatever is
// missing or differs (so a player only needs the exe, and a newer client updates its files).
// A file that is in use (the DLL while the game runs with it) is left as it is.
// Returns a short note for the status line ("" when everything was already in place).
std::wstring unpackEmbedded(const std::filesystem::path& dir);
