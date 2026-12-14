#pragma once
#include "actionmgr.hpp"
#include "levelset.hpp"

struct Circuit {
    usize matched = 0, targets = 0, gates = 0, open = 0;
    bool active() const { return targets && matched == targets; }
};

class Puzzle {
    struct Gate {
        usize index;
        bool initially_open;
    };
    std::vector<usize> shadows;
    std::vector<Gate> gates;
    double transition_time = 0;
    void update_gates(bool animate);

  public:
    const LevelInfo info;
    World world;
    ActionManager player;
    std::array<Circuit, 5> colors;
    usize moves = 0, matched = 0;
    double elapsed = 0;
    bool solved = false, expired = false;
    Puzzle(const LevelInfo& level, IsometricView& iso, MergedTexture& merged, const World* preview = nullptr);
    usize targets() const { return shadows.size(); }
    void advance(double dt, double tick_duration, bool running);
    void input(bool running = false);
    void tick();
};
