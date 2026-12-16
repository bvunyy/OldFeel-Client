// Exercises the client's pack logic against a fake Bedrock Users folder (OLDFEEL_USERS_DIR).
// Usage: packs_test.exe <packs dir>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include "../client/packs.h"

int wmain(int argc, wchar_t** argv) {
    fs::path packsDir = argv[1];
    auto profiles = listProfiles();
    if (argc > 3 && std::wstring(argv[2]) == L"sky") {   // packs_test.exe <packs dir> sky <shift>
        SkyFixResult r = buildSkyFix(profiles[0], _wtof(argv[3]));
        wprintf(L"sky fix: made=%d source=%s error=%s uuid=%S\n", r.made, r.sourceName.c_str(), r.error.c_str(), r.pack.uuid.c_str());
        return r.made ? 0 : 1;
    }
    wprintf(L"profiles (last used first):\n");
    for (auto& p : profiles) wprintf(L"  %s\n", p.id.c_str());
    auto packs = loadClientPacks(packsDir);
    for (auto& p : packs) printf("pack %-20s %s  [%s]\n", p.folder.c_str(), p.uuid.c_str(), p.version.c_str());

    std::vector<ClientPack> on;
    for (const char* f : { "hurt_colour", "swing", "firstperson_118", "look_118", "sky_118", "hand_bob" })
        for (auto& p : packs) if (p.folder == f) on.push_back(p);
    int imported = -1;
    std::wstring err = applyPacks(packsDir, packs, on, profiles[0], &imported);
    wprintf(L"apply: %s, imported %d\n", err.empty() ? L"ok" : err.c_str(), imported);

    std::ifstream f(profiles[0].pe / L"global_resource_packs.json");
    std::stringstream ss; ss << f.rdbuf();
    printf("--- resulting global_resource_packs.json ---\n%s\n", ss.str().c_str());
    printf("active client packs:");
    for (auto& a : activeClientPacks(packs, profiles[0])) printf(" %s", a.c_str());
    printf("\n");

    // second apply with fewer packs must not duplicate or lose anything
    on.resize(1);
    applyPacks(packsDir, packs, on, profiles[0], &imported);
    printf("second apply imported %d (expect 0)\n", imported);
    printf("after re-apply with only hurt_colour:");
    for (auto& a : activeClientPacks(packs, profiles[0])) printf(" %s", a.c_str());
    printf("\n");
    return 0;
}
