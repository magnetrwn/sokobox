#pragma once
#include "typedef.hpp"
#include <string>
#include <vector>

struct LevelInfo {
    std::string name, description, hint, type, path;
    usize id, width, height, x, y, timeout;
    bool valid;
    bool playable() const { return valid && type == "box"; }
};

struct LevelSet {
    std::string name, author, description;
    std::vector<LevelInfo> levels;
    static LevelSet read(const std::string& directory);
};

struct LevelLibrary {
    static const char* root() { return DirectoryExists("levels") ? "levels" : "static/levels"; }
    std::vector<LevelSet> sets;
    std::vector<std::string> errors;
    void scan(const std::string& root);
};
