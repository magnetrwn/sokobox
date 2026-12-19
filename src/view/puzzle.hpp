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

using Inventory = std::array<usize, item_types.size()>;

// Walk the populated slots in HUD order. A missing selection starts at the first slot.
template<usize N>
int next_item(const std::array<usize, N>& counts, int current, int direction) {
    for (usize i = 0; i < N; ++i) {
        current = (current + direction + int(N)) % int(N);
        if (counts[current])
            return current;
    }
    return -1;
}

class Puzzle {
    struct UndoEntry {
        usize change_start, x, y, moves;
        Inventory items;
        std::array<usize, gem_types.size()> collected;
    };
    std::vector<UndoEntry> history;

    struct Gate {
        usize index;
        bool initially_open;
    };
    std::vector<usize> shadows;
    std::vector<Gate> gates;
    usize shadow_count = 0;
    int selection = -1, pending_item = -1;
    bool ctrl_held = false, wait_for_release = false;
    void select_item();
    void use_item(Item item);
    void use_nitro(usize x, usize y);
    void record_action(usize start, usize x, usize y);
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
    Inventory items{};
    int selected_item() const { return selection; }
    usize moves = 0, matched = 0;
    double elapsed = 0;
    bool solved = false, expired = false;
    Puzzle(const LevelInfo& level, IsometricView& iso, MergedTexture& merged, const World* preview = nullptr);
    usize targets() const { return info.gem_goal() ? pickups.total : shadow_count; }
    usize progress() const { return info.gem_goal() ? pickups.collected : matched; }
    void advance(double dt, double tick_duration, bool running);
    bool can_undo() const { return !expired && !history.empty(); }
    void undo();
    void input(bool running = false);
    void tick();
};
