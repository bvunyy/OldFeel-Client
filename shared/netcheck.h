#pragma once
// Tells a home network problem (Wi-Fi, router) from one further out: pings the router and a public
// address (1.1.1.1, Cloudflare) side by side. This is not the ping to the game's server.
#include <algorithm>
#include <mutex>
#include <string>
#include <vector>

// ---- the judging, free of Windows so test/net_test.cpp can check it ----
struct PingStats {
    int sent = 0, lost = 0, spikes = 0;    // spike = 60 ms or more above the usual time
    int last = -1, usual = -1, worst = -1; // ms, -1 = none
    bool answers() const { return sent > lost; }
    double lossPercent() const { return sent ? 100.0 * lost / sent : 0; }
    bool bad() const { return answers() && sent >= 10 && ((lost >= 2 && lost * 20 >= sent) || spikes >= 2); }
};
PingStats pingStats(const std::vector<int>& ms);    // -1 = no answer

// Home needs both to be bad: many routers answer pings late when nothing is wrong.
enum class NetVerdict { Fine, Home, Beyond, Somewhere, Silent };
NetVerdict judge(const PingStats& router, const PingStats& internet);
std::wstring netLine(const PingStats& router, const PingStats& internet);    // for the in-game counter

// ---- measuring ----
struct Route { bool ok = false; unsigned long router = 0; bool wifi = false, real = false; double mbit = 0; };   // router 0 = none (VPN)
Route currentRoute();
constexpr unsigned long PUBLIC_ADDRESS = 0x01010101;   // 1.1.1.1

// Pings one address again and again on its own thread while it is on; keeps the last `keep` results.
class Pinger {
public:
    Pinger(int everyMs, size_t keep) : every_(everyMs), keep_(keep) {}
    void set(unsigned long address);      // 0 = pause; another address starts over
    std::vector<int> results();
private:
    static unsigned long __stdcall run(void* self);
    std::mutex mu_;
    std::vector<int> ms_;
    unsigned long address_ = 0;
    int every_;
    size_t keep_;
    bool started_ = false;
};
