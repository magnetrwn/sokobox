#pragma once
#include "actionmgr.hpp"
#include "levelset.hpp"

struct Circuit {
    usize matched = 0, targets = 0, gates = 0, open = 0;
    bool active() const { return targets && matched == targets; }
};

struct GemCount {
    usize collected = 0, total = 0;
};

class Puzzle {
    struct UndoEntry {
        usize change_start, x, y;
        std::array<usize, gem_types.size()> collected;
    };
    std::vector<UndoEntry> history;

    struct Gate {
        usize index;
        bool initially_open;
    };
    std::vector<usize> shadows;
    std::vector<Gate> gates;
    double transition_time = 0;
    enum class GateUpdate { Spawn, Move, Restore };
    void update_gates(GateUpdate mode);
    void update_goal();

  public:
    const LevelInfo info;
    World world;
    ActionManager player;
    std::array<Circuit, 5> colors;
    std::array<GemCount, gem_types.size()> gems;
    GemCount pickups;
    usize moves = 0, matched = 0;
    double elapsed = 0;
    bool solved = false, expired = false;
    Puzzle(const LevelInfo& level, IsometricView& iso, MergedTexture& merged, const World* preview = nullptr);
    usize targets() const { return info.gem_goal() ? pickups.total : shadows.size(); }
    usize progress() const { return info.gem_goal() ? pickups.collected : matched; }
    void advance(double dt, double tick_duration, bool running);
    bool can_undo() const { return !expired && !history.empty(); }
    void undo();
    void input(bool running = false);
    void tick();
};
