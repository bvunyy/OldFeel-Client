#pragma once
#include <filesystem>
#include <string>
#include <vector>

// Line-based editor for config.ini: keeps comments and order, updates "key=value" lines in place
// and appends keys that aren't there yet.
class Ini {
public:
    explicit Ini(std::filesystem::path path) : path_(std::move(path)) {}
    bool load();
    bool save() const;
    std::string get(const std::string& key, const std::string& def) const;
    double getNum(const std::string& key, double def) const;
    void set(const std::string& key, const std::string& value);
    void setNum(const std::string& key, double value, int decimals = 2);
    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
    std::vector<std::string> lines_;
};
