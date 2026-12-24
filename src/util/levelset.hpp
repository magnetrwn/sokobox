#pragma once
#include "typedef.hpp"
#include "../audio/bytebeat.hpp"
#include <map>
#include <string>
#include <vector>

struct LevelInfo {
    std::string name, description, hint, type, path;
    usize id{}, width{}, height{}, x{}, y{}, timeout{};
    int track = -1;
    bool valid = false;
    bool gem_goal() const { return type == "gem"; }
    bool supported() const { return type == "box" || gem_goal(); }
    bool playable() const { return valid && supported(); }
};

struct LevelSet {
    std::string name, author, description;
    std::vector<LevelInfo> levels;
    using Tracks = std::map<int, audio::Track>;
    Tracks tracks;
    int music = -1;
    // Local IDs have at most nine digits. Reserve a separate range for sokobox.ini.
    static constexpr int defaultBase = 1000000000;
    static std::map<std::string, std::string> track_fields(const audio::Track& track);
    static const Tracks& default_tracks();
    static int append_default_track(const audio::Track& track);
    static int global_track();
    static std::string track_reference(int id);
    static const audio::Track* default_track(int id);
    const audio::Track* music_for(const LevelInfo& level, int global) const;
    const audio::Track* track(int id) const;
    // Web imports can return a newly composed name.
    // cppcheck-suppress returnByReference
    std::string display_name() const;
    static LevelSet read(const std::string& directory);
};

struct LevelLibrary {
    static const char* root() {
#ifdef __EMSCRIPTEN__
        return "/sokobox/levels";
#else
        return DirectoryExists("levels") ? "levels" : "static/levels";
#endif
    }
    std::vector<LevelSet> sets;
    std::vector<std::string> errors;
    void scan(const std::string& root);
};
