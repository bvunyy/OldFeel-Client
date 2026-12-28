#include "netreport.h"
#include <windows.h>

static std::wstring describe(const wchar_t* who, const PingStats& p) {
    std::wstring s = std::wstring(who) + L" " + std::to_wstring(std::max(1, p.usual)) + L" ms, worst " + std::to_wstring(std::max(1, p.worst)) + L" ms, ";
    return s + (p.lost ? std::to_wstring(p.lost) + L" of " + std::to_wstring(p.sent) + L" lost." : L"none lost.");
}

std::vector<Finding> connectionFindings(const Route& route, const WifiInfo& wifi, const PingStats& router, const PingStats& internet, bool steadyWifiOn) {
    std::vector<Finding> out;
    if (!route.ok) { out.push_back({ Finding::Warn, L"No internet connection found." }); return out; }
    const std::wstring speed = route.mbit >= 1 ? L" (" + std::to_wstring((int)(route.mbit + 0.5)) + L" Mbit/s)" : L"";
    if (!route.real) out.push_back({ Finding::Warn, L"Connected through a VPN or virtual network: that often adds ping. Try without it." });
    else if (!route.wifi) out.push_back({ Finding::Good, L"Connected by cable" + speed + L", the best way to play." });
    else {
        out.push_back({ Finding::Info, L"Connected by Wi-Fi" + speed + L"." });
        if (wifi.connected && wifi.rssi < 0) {
            if (wifi.rssi < -70) out.push_back({ Finding::Warn, L"Weak Wi-Fi signal (" + std::to_wstring(wifi.rssi) + L" dBm): move closer to the router, or use a cable." });
            else out.push_back({ Finding::Good, L"Wi-Fi signal is fine (" + std::to_wstring(wifi.rssi) + L" dBm)." });
        }
        // channels 1 to 14 are 2.4 GHz, but 6 GHz reuses the numbers: a fast link rules 2.4 out
        if (wifi.connected && wifi.channel >= 1 && wifi.channel <= 14 && route.mbit > 0 && route.mbit <= 300)
            out.push_back({ Finding::Warn, L"Probably on 2.4 GHz Wi-Fi, which is slower and shared with neighbours: pick the 5 GHz network if you have one." });
        if (!steadyWifiOn) out.push_back({ Finding::Info, L"Steady Wi-Fi is off: it stops Windows searching for networks while you play." });
    }
    if (router.answers()) out.push_back({ router.bad() ? Finding::Warn : Finding::Good, describe(L"Router:", router) });
    else if (route.router) out.push_back({ Finding::Info, L"Your router doesn't answer pings, so it can't be judged on its own." });
    if (internet.answers()) out.push_back({ internet.bad() ? Finding::Warn : Finding::Good, describe(L"Internet:", internet) });
    switch (judge(router, internet)) {
    case NetVerdict::Fine: out.push_back({ Finding::Good, L"Your connection looks steady right now. If a server still lags, it's likely the server or the way to it." }); break;
    case NetVerdict::Home: out.push_back({ Finding::Warn, route.wifi ? L"The trouble starts at home: it's your Wi-Fi or router, not your provider." : L"The trouble starts at home: check the cable and router." }); break;
    case NetVerdict::Beyond: out.push_back({ Finding::Warn, L"Your home network is fine; the trouble is past the router: your line or provider." }); break;
    case NetVerdict::Somewhere: out.push_back({ Finding::Warn, L"The connection is unsteady. Try a cable to see if it's the Wi-Fi." }); break;
    case NetVerdict::Silent: out.push_back({ Finding::Info, L"Nothing answered the pings; this network probably blocks them." }); break;
    }
    return out;
}

std::vector<Finding> checkConnection(bool steadyWifiOn) {
    // never destroyed: their threads outlive the check, paused
    static Pinger& router = *new Pinger(250, 40);
    static Pinger& internet = *new Pinger(250, 40);
    Route route = currentRoute();
    router.set(0); internet.set(0);
    if (route.ok) { router.set(route.router); internet.set(PUBLIC_ADDRESS); Sleep(10000); }
    PingStats r = pingStats(router.results()), i = pingStats(internet.results());
    router.set(0); internet.set(0);
    return connectionFindings(route, wifiInfo(), r, i, steadyWifiOn);
}
