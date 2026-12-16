#include "ini.h"
#include <cstdio>
#include <fstream>
#include <sstream>

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    size_t b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

static bool keyOf(const std::string& line, std::string& key) {
    std::string t = trim(line);
    if (t.empty() || t[0] == '#') return false;
    size_t eq = t.find('=');
    if (eq == std::string::npos) return false;
    key = trim(t.substr(0, eq));
    return true;
}

bool Ini::load() {
    lines_.clear();
    std::ifstream f(path_);
    if (!f) return false;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines_.push_back(line);
    }
    return true;
}

bool Ini::save() const {
    std::filesystem::path tmp = path_;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        for (const auto& l : lines_) f << l << "\r\n";
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path_, ec);   // atomic-ish replace, so the DLL never reads half a file
    return !ec;
}

std::string Ini::get(const std::string& key, const std::string& def) const {
    std::string k;
    for (const auto& l : lines_)
        if (keyOf(l, k) && k == key) return trim(l.substr(l.find('=') + 1));
    return def;
}

double Ini::getNum(const std::string& key, double def) const {
    try { return std::stod(get(key, std::to_string(def))); } catch (...) { return def; }
}

void Ini::set(const std::string& key, const std::string& value) {
    std::string k;
    for (auto& l : lines_)
        if (keyOf(l, k) && k == key) { l = key + "=" + value; return; }
    lines_.push_back(key + "=" + value);
}

void Ini::setNum(const std::string& key, double value, int decimals) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%.*f", decimals, value);
    set(key, buf);
}
