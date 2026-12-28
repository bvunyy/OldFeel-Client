// The connection judging with made-up pings, the wording, and the Wi-Fi restore file. With "live":
// also real pings to the router and 1.1.1.1 for 10 seconds. usage: net_test <empty folder> [live]
#include "../client/netreport.h"
#include <windows.h>
#include <cstdio>
#include <fstream>

static int bad = 0;
static void ok(bool v, const char* what) { printf("%s  %s\n", v ? "ok  " : "FAIL", what); bad += !v; }
static std::vector<int> pings(int n, int ms, std::vector<std::pair<int, int>> changes = {}) { std::vector<int> v(n, ms); for (auto& c : changes) v[c.first] = c.second; return v; }

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 1;
    const std::filesystem::path dir = argv[1];
    auto good = pingStats(pings(30, 14)), near_ = pingStats(pings(30, 2)), none = pingStats(pings(30, -1));
    auto spiky = pingStats(pings(30, 14, { { 4, 180 }, { 9, 200 } })), lossy = pingStats(pings(30, 14, { { 4, -1 }, { 9, -1 }, { 29, -1 } }));
    auto nearSpiky = pingStats(pings(30, 2, { { 4, 160 }, { 9, 190 } }));
    ok(good.usual == 14 && !good.bad() && spiky.spikes == 2 && spiky.bad() && lossy.lost == 3 && lossy.bad(), "steady, spiky and lossy pings");
    ok(!pingStats(pings(30, 14, { { 4, 180 } })).bad() && !pingStats(pings(30, 14, { { 4, -1 } })).bad(), "one slow or lost ping is nothing");
    ok(!pingStats(pings(5, 14, { { 1, -1 }, { 2, -1 } })).bad(), "too few pings to judge");
    ok(!pingStats(pings(30, 150)).bad(), "far away but steady is fine");
    ok(judge(near_, good) == NetVerdict::Fine && judge(nearSpiky, spiky) == NetVerdict::Home && judge(near_, lossy) == NetVerdict::Beyond, "home or beyond");
    ok(judge(nearSpiky, good) == NetVerdict::Fine, "a router that's only slow at pings isn't blamed");
    ok(judge(none, lossy) == NetVerdict::Somewhere && judge(none, none) == NetVerdict::Silent && judge(near_, none) == NetVerdict::Beyond, "silent routers and networks");
    ok(judge({}, {}) == NetVerdict::Silent && judge(near_, {}) == NetVerdict::Silent, "nothing measured yet");
    ok(netLine(near_, good) == L"Router 2 ms   Internet 14 ms   Loss 0%" && netLine(near_, lossy) == L"Router 2 ms   Internet lost   Loss 10%", "in-game line");
    ok(netLine(none, good) == L"Internet 14 ms   Loss 0%" && netLine(near_, none) == L"Router 2 ms   Internet: no answer" && netLine({}, {}) == L"Measuring ping...", "in-game line, silent ones");

    auto has = [](const std::vector<Finding>& f, const wchar_t* s) { for (auto& x : f) if (x.text.find(s) != std::wstring::npos) return true; return false; };
    Route cable{ true, 1, false, true, 1000 }, wifi{ true, 1, true, true, 144 }, fast{ true, 1, true, true, 1200 }, vpn{ true, 0, false, false, 100 };
    ok(has(connectionFindings(cable, {}, near_, good, false), L"cable (1000") && !has(connectionFindings(cable, {}, near_, good, false), L"Steady"), "check: cable");
    auto w = connectionFindings(wifi, { true, -78, 6, false }, nearSpiky, spiky, false);
    ok(has(w, L"Weak") && has(w, L"2.4 GHz") && has(w, L"Steady Wi-Fi is off") && has(w, L"starts at home"), "check: weak 2.4 GHz Wi-Fi");
    auto f = connectionFindings(fast, { true, -50, 5, true }, near_, lossy, true);
    ok(has(f, L"signal is fine") && !has(f, L"2.4") && !has(f, L"Steady") && has(f, L"provider"), "check: good 6 GHz Wi-Fi, provider trouble");
    ok(!has(connectionFindings(wifi, { true, 0, 0, false }, near_, good, true), L"signal"), "check: a driver that doesn't tell the signal");
    ok(has(connectionFindings(vpn, {}, {}, good, false), L"VPN") && has(connectionFindings({}, {}, {}, {}, false), L"No internet"), "check: VPN and no connection");

    WifiBefore b; b.haveCard = b.havePower = true; b.card = { 1, 2, 3, { 4, 5, 6, 7, 8, 9, 10, 11 } }; b.scheme = { 9, 8, 7, { 6, 5, 4, 3, 2, 1, 0, 9 } }; b.scan = 1; b.streaming = 0; b.ac = 0; b.dc = 2;
    WifiBefore c = parseWifiBefore(wifiBeforeText(b));
    ok(c.haveCard && c.havePower && c.card == b.card && c.scheme == b.scheme && c.scan == 1 && c.streaming == 0 && c.ac == 0 && c.dc == 2, "restore file reads back the same");
    ok(!parseWifiBefore("card nonsense 1 0\npower {00000000-0000-0000-0000-000000000000} 99 1\n").haveCard && !parseWifiBefore("power {00000009-0008-0007-0605-040302010009} 99 1").havePower && !parseWifiBefore("").haveCard, "a broken restore file is ignored");
    ok(!restoreWifiIfGameGone(dir, false), "nothing to restore without a file");
    { std::ofstream(dir / L"wifi_restore.txt") << "broken"; }
    ok(!restoreWifiIfGameGone(dir, true) && std::filesystem::exists(dir / L"wifi_restore.txt"), "left alone while the game runs");
    ok(restoreWifiIfGameGone(dir, false) && !std::filesystem::exists(dir / L"wifi_restore.txt"), "cleared once the game is gone");
    ok(steadyWifiTick(dir, false).empty(), "off from the start: touches nothing");

    if (argc > 2) {
        ULONGLONG t0 = GetTickCount64();
        for (auto& x : checkConnection(false)) printf("      [%s] %ls\n", x.level == Finding::Warn ? "fix" : x.level == Finding::Good ? "ok" : "info", x.text.c_str());
        printf("      took %.1f s\n", (GetTickCount64() - t0) / 1000.0);
        WifiInfo i = wifiInfo(); printf("      wifi connected=%d\n", i.connected);
    }
    printf(bad ? "%d FAILED\n" : "all passed\n", bad);
    return bad;
}
