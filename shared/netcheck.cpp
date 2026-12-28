#include <winsock2.h>
#include <windows.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <netioapi.h>
#include "netcheck.h"

#pragma comment(lib, "iphlpapi.lib")

PingStats pingStats(const std::vector<int>& ms) {
    PingStats s;
    std::vector<int> got;
    for (int v : ms) { s.sent++; if (v < 0) s.lost++; else got.push_back(v); }
    if (!ms.empty()) s.last = ms.back();
    if (got.empty()) return s;
    s.worst = *std::max_element(got.begin(), got.end());
    std::vector<int> sorted = got;
    std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
    s.usual = sorted[sorted.size() / 2];
    for (int v : got) s.spikes += v >= s.usual + 60;
    return s;
}

NetVerdict judge(const PingStats& router, const PingStats& internet) {
    if (!internet.answers()) return router.answers() && internet.sent >= 10 ? NetVerdict::Beyond : NetVerdict::Silent;
    if (!internet.bad()) return NetVerdict::Fine;
    if (!router.answers()) return NetVerdict::Somewhere;
    return router.bad() ? NetVerdict::Home : NetVerdict::Beyond;
}

std::wstring netLine(const PingStats& router, const PingStats& internet) {
    auto ms = [](const PingStats& p) { return p.last < 0 ? std::wstring(L"lost") : std::to_wstring(std::max(1, p.last)) + L" ms"; };
    if (!internet.sent) return L"Measuring ping...";
    std::wstring s;
    if (router.answers()) s += L"Router " + ms(router) + L"   ";
    if (!internet.answers()) return s + L"Internet: no answer";
    return s + L"Internet " + ms(internet) + L"   Loss " + std::to_wstring((int)(internet.lossPercent() + 0.5)) + L"%";
}

Route currentRoute() {
    Route r;
    SOCKADDR_INET to{}, from{};
    to.Ipv4.sin_family = AF_INET;
    to.Ipv4.sin_addr.s_addr = PUBLIC_ADDRESS;
    MIB_IPFORWARD_ROW2 row{};
    if (GetBestRoute2(nullptr, 0, nullptr, &to, 0, &row, &from) != NO_ERROR) return r;
    r.ok = true;
    r.router = row.NextHop.Ipv4.sin_addr.s_addr;
    MIB_IF_ROW2 i{};
    i.InterfaceLuid = row.InterfaceLuid;
    if (GetIfEntry2(&i) == NO_ERROR) {
        r.wifi = i.Type == IF_TYPE_IEEE80211;
        r.real = i.InterfaceAndOperStatusFlags.HardwareInterface;
        r.mbit = i.ReceiveLinkSpeed / 1e6;
    }
    return r;
}

void Pinger::set(unsigned long address) {
    std::lock_guard<std::mutex> l(mu_);
    if (address != address_) { ms_.clear(); address_ = address; }
    if (address && !started_) {
        started_ = true;
        if (HANDLE t = CreateThread(nullptr, 0, run, this, 0, nullptr)) CloseHandle(t);
    }
}

std::vector<int> Pinger::results() {
    std::lock_guard<std::mutex> l(mu_);
    return ms_;
}

// Lives as long as the program, so a Pinger must too.
unsigned long __stdcall Pinger::run(void* self) {
    Pinger& p = *static_cast<Pinger*>(self);
    HANDLE icmp = IcmpCreateFile();
    if (icmp == INVALID_HANDLE_VALUE) return 0;
    for (;;) {
        unsigned long to;
        { std::lock_guard<std::mutex> l(p.mu_); to = p.address_; }
        if (!to) { Sleep(200); continue; }
        char data[32] = "OldFeel connection check";
        char reply[sizeof(ICMP_ECHO_REPLY) + sizeof(data) + 8 + 64];
        ULONGLONG t0 = GetTickCount64();
        DWORD n = IcmpSendEcho(icmp, to, data, sizeof(data), nullptr, reply, sizeof(reply), 1000);
        const auto* e = reinterpret_cast<ICMP_ECHO_REPLY*>(reply);
        int ms = n && e->Status == IP_SUCCESS ? (int)e->RoundTripTime : -1;
        {
            std::lock_guard<std::mutex> l(p.mu_);
            if (p.address_ == to) { p.ms_.push_back(ms); if (p.ms_.size() > p.keep_) p.ms_.erase(p.ms_.begin()); }
        }
        ULONGLONG took = GetTickCount64() - t0;
        if (took < (ULONGLONG)p.every_) Sleep((DWORD)(p.every_ - took));
    }
}
