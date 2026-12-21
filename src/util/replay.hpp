#pragma once
#include "levelset.hpp"

class World;

enum class ReplayMode : u8 { Actions = 0, Full = 1 };
enum class Action : u8 { NE, SE, NW, SW, Sprint, Walk, Nitro, Undo, Finish };

struct ReplayEvent {
    u64 us;      // Relative to the start of the attempt, including idle time.
    u16 ticks;   // Completed transition steps since the preceding event.
    Action action;
};

struct ReplayInfo {
    std::string set, level;
    u64 fingerprint = 0, duration = 0, seed = 0;
    u32 id = 0, moves = 0, tickUs = 0;
    u8 steps = 0;
};

struct Replay {
    ReplayInfo info;
    std::vector<ReplayEvent> events;

    static const char* root();
    static u64 fingerprint(const LevelInfo& level, const World& board);
    static Replay read(const std::string& path, bool headerOnly = false);
    std::string save(const std::string& directory = root()) const;
};

struct ReplayEntry {
    std::string path;
    ReplayInfo info;
};

struct ReplayLibrary {
    std::vector<ReplayEntry> entries;
    std::vector<std::string> errors;
    void scan(const std::string& directory = Replay::root());
};
