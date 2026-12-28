#include "steadywifi.h"
#include <objbase.h>
#include <powrprof.h>
#include <wlanapi.h>
#include <cstdio>
#include <fstream>
#include <sstream>

#pragma comment(lib, "powrprof.lib")
#pragma comment(lib, "ole32.lib")

namespace {

// Power plan > Wireless Adapter Settings > Power Saving Mode
const GUID POWER_WIFI = { 0x19cbb8fa, 0x5279, 0x450e, { 0x9f, 0xac, 0x8a, 0x3d, 0x5f, 0xed, 0xd0, 0xc1 } };
const GUID POWER_WIFI_SAVING = { 0x12bbebe6, 0x58d6, 0x4636, { 0x95, 0xbb, 0x32, 0x17, 0xef, 0x86, 0x7c, 0x1a } };

struct Wlan {      // loaded by hand: a PC without the Wi-Fi service must still start the game
    decltype(&WlanOpenHandle) open = nullptr;
    decltype(&WlanCloseHandle) close = nullptr;
    decltype(&WlanEnumInterfaces) list = nullptr;
    decltype(&WlanQueryInterface) query = nullptr;
    decltype(&WlanSetInterface) set = nullptr;
    decltype(&WlanFreeMemory) free = nullptr;
    Wlan() {
        HMODULE m = LoadLibraryExW(L"wlanapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!m) return;
        open = (decltype(open))GetProcAddress(m, "WlanOpenHandle"); close = (decltype(close))GetProcAddress(m, "WlanCloseHandle");
        list = (decltype(list))GetProcAddress(m, "WlanEnumInterfaces"); query = (decltype(query))GetProcAddress(m, "WlanQueryInterface");
        set = (decltype(set))GetProcAddress(m, "WlanSetInterface"); free = (decltype(free))GetProcAddress(m, "WlanFreeMemory");
    }
    bool ok() const { return open && close && list && query && set && free; }
};
const Wlan& api() { static Wlan w; return w; }

class Session {
public:
    Session() { DWORD v = 0; if (api().ok() && api().open(2, nullptr, &v, &h_) != ERROR_SUCCESS) h_ = nullptr; }
    ~Session() { if (h_) api().close(h_, nullptr); }
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    bool connectedCard(GUID& out) const {
        WLAN_INTERFACE_INFO_LIST* l = nullptr;
        if (!h_ || api().list(h_, nullptr, &l) != ERROR_SUCCESS) return false;
        bool found = false;
        for (DWORD i = 0; i < l->dwNumberOfItems && !found; i++)
            if (l->InterfaceInfo[i].isState == wlan_interface_state_connected) { out = l->InterfaceInfo[i].InterfaceGuid; found = true; }
        api().free(l);
        return found;
    }
    bool get(const GUID& card, WLAN_INTF_OPCODE op, long& v) const {
        DWORD size = 0; void* d = nullptr;
        if (!h_ || api().query(h_, &card, op, nullptr, &size, &d, nullptr) != ERROR_SUCCESS) return false;
        if (size >= sizeof(LONG)) v = *static_cast<LONG*>(d);
        api().free(d);
        return size >= sizeof(LONG);
    }
    DWORD set(const GUID& card, WLAN_INTF_OPCODE op, long v) const {
        BOOL b = v != 0;
        return h_ ? api().set(h_, &card, op, sizeof(b), &b, nullptr) : ERROR_INVALID_HANDLE;
    }
private:
    HANDLE h_ = nullptr;
};

std::string guidText(const GUID& g) {
    wchar_t w[64]; StringFromGUID2(g, w, 64);
    std::string s; for (const wchar_t* p = w; *p; p++) s += (char)*p;
    return s;
}
bool guidParse(const std::string& s, GUID& g) { return SUCCEEDED(CLSIDFromString(std::wstring(s.begin(), s.end()).c_str(), &g)); }

std::filesystem::path file(const std::filesystem::path& dir) { return dir / L"wifi_restore.txt"; }
WifiBefore load(const std::filesystem::path& dir) {
    std::ifstream in(file(dir), std::ios::binary);
    std::stringstream ss; ss << in.rdbuf();
    return parseWifiBefore(ss.str());
}
bool save(const std::filesystem::path& dir, const WifiBefore& b) {
    std::ofstream out(file(dir), std::ios::binary | std::ios::trunc);
    out << wifiBeforeText(b);
    out.close();
    return !out.fail();
}

void applyScheme(const GUID& scheme) {       // a changed value counts once the plan is set again; only if it's the one in use
    GUID* now = nullptr;
    if (PowerGetActiveScheme(nullptr, &now) != ERROR_SUCCESS) return;
    if (*now == scheme) PowerSetActiveScheme(nullptr, now);
    LocalFree(now);
}

void putBack(const std::filesystem::path& dir, const Session& s) {
    WifiBefore b = load(dir);
    if (b.haveCard) {
        s.set(b.card, wlan_intf_opcode_background_scan_enabled, b.scan);       // refused while not connected: then it's already back
        s.set(b.card, wlan_intf_opcode_media_streaming_mode, b.streaming);
    }
    if (b.havePower) {
        DWORD ac = 1, dc = 1;                                                   // changed by hand since: leave that
        if (PowerReadACValueIndex(nullptr, &b.scheme, &POWER_WIFI, &POWER_WIFI_SAVING, &ac) == ERROR_SUCCESS && ac == 0)
            PowerWriteACValueIndex(nullptr, &b.scheme, &POWER_WIFI, &POWER_WIFI_SAVING, b.ac);
        if (PowerReadDCValueIndex(nullptr, &b.scheme, &POWER_WIFI, &POWER_WIFI_SAVING, &dc) == ERROR_SUCCESS && dc == 0)
            PowerWriteDCValueIndex(nullptr, &b.scheme, &POWER_WIFI, &POWER_WIFI_SAVING, b.dc);
        applyScheme(b.scheme);
    }
    std::error_code ec;
    std::filesystem::remove(file(dir), ec);
}

} // namespace

std::string wifiBeforeText(const WifiBefore& b) {
    std::string s;
    if (b.haveCard) s += "card " + guidText(b.card) + " " + std::to_string(b.scan) + " " + std::to_string(b.streaming) + "\n";
    if (b.havePower) s += "power " + guidText(b.scheme) + " " + std::to_string(b.ac) + " " + std::to_string(b.dc) + "\n";
    return s;
}

WifiBefore parseWifiBefore(const std::string& text) {
    WifiBefore b;
    std::istringstream ss(text);
    std::string line;
    while (std::getline(ss, line)) {
        std::istringstream l(line);
        std::string kind, id; long x = 0, y = 0;
        GUID g{};
        if (!(l >> kind >> id >> x >> y) || !guidParse(id, g) || x < 0 || y < 0 || x > 3 || y > 3) continue;
        if (kind == "card") { b.haveCard = true; b.card = g; b.scan = x; b.streaming = y; }
        if (kind == "power") { b.havePower = true; b.scheme = g; b.ac = (unsigned long)x; b.dc = (unsigned long)y; }
    }
    return b;
}

std::string steadyWifiTick(const std::filesystem::path& dir, bool on) {
    static Session* s = nullptr;          // kept open: some of this only lasts as long as the program that asked for it
    static bool power = false;
    static int refused = 0;
    if (!on) {
        if (!s) return "";
        putBack(dir, *s);
        delete s; s = nullptr; power = false; refused = 0;
        return "steady wifi: off, settings put back";
    }
    if (!s) s = new Session;
    GUID card{};
    if (!s->connectedCard(card)) { refused = 0; return ""; }      // cable, or Wi-Fi is reconnecting: again once it's up
    std::string done;
    WifiBefore b = load(dir);

    long scan = 1, streaming = 0;
    const bool haveScan = s->get(card, wlan_intf_opcode_background_scan_enabled, scan);
    const bool haveStreaming = s->get(card, wlan_intf_opcode_media_streaming_mode, streaming);
    if (((haveScan && scan) || (haveStreaming && !streaming)) && refused < 3) {
        if (!b.haveCard || !(b.card == card)) { b.haveCard = true; b.card = card; b.scan = scan; b.streaming = streaming; }
        if (!save(dir, b)) { refused = 3; return "steady wifi: can't write wifi_restore.txt, nothing changed"; }
        DWORD r1 = haveScan && scan ? s->set(card, wlan_intf_opcode_background_scan_enabled, 0) : ERROR_SUCCESS;
        DWORD r2 = haveStreaming && !streaming ? s->set(card, wlan_intf_opcode_media_streaming_mode, 1) : ERROR_SUCCESS;
        refused++;                                                    // a driver that ignores it isn't asked forever
        char t[128]; snprintf(t, sizeof(t), "steady wifi: background search off (%lu), low delay on (%lu)", r1, r2);
        done = t;
    }
    if (!power) {
        power = true;
        GUID* scheme = nullptr;
        DWORD ac = 0, dc = 0;
        if (PowerGetActiveScheme(nullptr, &scheme) == ERROR_SUCCESS) {
            bool have = PowerReadACValueIndex(nullptr, scheme, &POWER_WIFI, &POWER_WIFI_SAVING, &ac) == ERROR_SUCCESS &&
                        PowerReadDCValueIndex(nullptr, scheme, &POWER_WIFI, &POWER_WIFI_SAVING, &dc) == ERROR_SUCCESS;
            if (have && (ac || dc)) {
                if (!b.havePower) { b.havePower = true; b.scheme = *scheme; b.ac = ac; b.dc = dc; }
                if (save(dir, b)) {
                    PowerWriteACValueIndex(nullptr, scheme, &POWER_WIFI, &POWER_WIFI_SAVING, 0);
                    PowerWriteDCValueIndex(nullptr, scheme, &POWER_WIFI, &POWER_WIFI_SAVING, 0);
                    PowerSetActiveScheme(nullptr, scheme);
                    done += (done.empty() ? "steady wifi: " : ", ") + std::string("power saving off");
                }
            }
            LocalFree(scheme);
        }
    }
    return done;
}

bool restoreWifiIfGameGone(const std::filesystem::path& dir, bool gameRunning) {
    std::error_code ec;
    if (gameRunning || !std::filesystem::exists(file(dir), ec)) return false;
    Session s;
    putBack(dir, s);
    return true;
}

WifiInfo wifiInfo() {
    WifiInfo w;
    Session s;
    GUID card{};
    if (!s.connectedCard(card)) return w;
    w.connected = true;
    long scan = 1;
    s.get(card, wlan_intf_opcode_rssi, w.rssi);
    s.get(card, wlan_intf_opcode_channel_number, w.channel);
    w.scanOff = s.get(card, wlan_intf_opcode_background_scan_enabled, scan) && scan == 0;
    return w;
}
