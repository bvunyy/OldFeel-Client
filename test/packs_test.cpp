// Exercises the client's pack logic against a fake Bedrock Users folder (OLDFEEL_USERS_DIR).
// Usage: packs_test.exe <packs dir>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <set>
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

    // all five 1.16 / 1.18 packs become one, in both versions, and the hurt colour stays its own
    int bad = 0;
    auto ok = [&](bool v, const char* what) { printf("%s  %s\n", v ? "ok  " : "FAIL", what); bad += !v; };
    const auto five = on;
    fs::path rp = bedrockUsersDir() / L"Shared" / L"games" / L"com.mojang" / L"resource_packs";
    for (const char* bob : { "hand_bob", "hand_bob_javaanims" }) {
        auto want = five;
        for (auto& w : want) if (w.folder == "hand_bob") for (auto& p : packs) if (p.folder == bob) w = p;
        auto one = combinePacks(packs, want);
        const std::string name = std::string(bob) == "hand_bob" ? "all_visuals" : "all_visuals_javaanims";
        ok(one.size() == 2 && one[0].folder == "hurt_colour" && one[1].folder == name, name.c_str());
        ok(applyPacks(packsDir, packs, one, profiles[0], &imported).empty() && imported == 1, "  installed, nothing else");
        fs::path dst = rp / ("OldFeel_" + name);
        std::set<std::string> anims; int files = 0; bool twice = false;
        for (auto& f : fs::recursive_directory_iterator(dst)) {
            files += f.is_regular_file();
            if (f.path().parent_path().filename() != L"animations") continue;
            std::ifstream in(f.path()); std::stringstream s; s << in.rdbuf();
            std::string t = s.str();
            for (size_t i = t.find("\"animation."); i != std::string::npos; i = t.find("\"animation.", i + 1)) twice |= !anims.insert(t.substr(i, t.find('"', i + 1) - i)).second;
        }
        printf("      %d files, %zu animations\n", files, anims.size());
        ok(!twice && anims.size() == 18 + 7 + 2 + 1, "  every animation once");
        ok(fs::exists(dst / L"textures" / L"items" / L"sign.png") && fs::exists(dst / L"fogs" / L"default_fog_setting.json") && !fs::exists(dst / L"oldfeel_parts.txt"), "  look and sky are in it");
        ok(!fs::exists(dst / L"textures" / L"models" / L"armor") && !fs::exists(dst / L"textures" / L"entity" / L"horse2" / L"armor"), "  no armour in it");
        auto now = activeClientPacks(packs, profiles[0]);
        bool all5 = true; for (auto& w : want) all5 &= std::find(now.begin(), now.end(), w.folder) != now.end();
        ok(all5, "  the client still sees every part as on");
        applyPacks(packsDir, packs, one, profiles[0], &imported);
        ok(imported == 0, "  not copied again next time");
    }
    { auto four = five; four.erase(four.begin() + 3); ok(combinePacks(packs, four).size() == four.size(), "one of the five off: single packs as before");
      applyPacks(packsDir, packs, four, profiles[0], &imported); auto now = activeClientPacks(packs, profiles[0]);
      ok(now.size() == four.size(), "  the combined pack leaves the list again"); }
    on = five;

    // second apply with fewer packs must not duplicate or lose anything
    on.resize(1);
    applyPacks(packsDir, packs, on, profiles[0], &imported);
    printf("second apply imported %d (expect 0)\n", imported);
    printf("after re-apply with only hurt_colour:");
    for (auto& a : activeClientPacks(packs, profiles[0])) printf(" %s", a.c_str());
    printf("\n%s\n", bad ? "FAILED" : "all passed");
    return bad;
}
