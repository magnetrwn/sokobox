#pragma once
#include "actionmgr.hpp"
#include "replay.hpp"

enum class StepMode { Single, Free };

struct Circuit {
    usize matched = 0, targets = 0, gates = 0, open = 0;
    bool active() const { return targets && matched == targets; }
};

struct GemCount {
    usize collected = 0, total = 0;
};

using Inventory = std::array<usize, item_types.size()>;

// The cancel slot sits immediately before item zero in the circular selector.
inline constexpr int cancel_item = -1;
inline constexpr int no_selection = -2;

template<usize N>
int next_item(const std::array<usize, N>& counts, int current, int direction) {
    int i = current == cancel_item && direction < 0 ? int(N) : std::max(current, cancel_item);
    for (i += direction; i >= 0 && i < int(N); i += direction)
        if (counts[i])
            return i;
    return current == no_selection ? no_selection : cancel_item;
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
    int selection = no_selection, pending_item = -1;
    bool ctrl_held = false, wait_for_release = false;
    int pending_direction = -1;
    void apply_input(bool running);
    void select_item();
    void use_item(Item item);
    void use_nitro(usize x, usize y);
    void record_action(usize start, usize x, usize y);
    Replay replay;
    usize cursor = 0;
    u16 ticks = 0;
    bool playback = false, sprint = false;
    bool busy() const { return world.is_player_moving() || world.is_tile_moving(); }
    void log_event(Action action);
    bool begin_move(bool running, int direction = -1);
    void play(double dt);
    double transition_time = 0;
    enum class GateUpdate { Spawn, Move, Restore };
    void update_gates(GateUpdate mode);
    void update_goal();

  public:
    const LevelInfo info;
    World world;
    ActionManager player;
    StepMode stepMode = StepMode::Single;
    std::array<Circuit, 5> colors;
    std::array<GemCount, gem_types.size()> gems;
    GemCount pickups;
    Inventory items{};
    int selected_item() const { return solved || expired ? no_selection : selection; }
    usize moves = 0, matched = 0;
    double elapsed = 0;
    bool solved = false, expired = false;
    Puzzle(const LevelInfo& level, IsometricView& iso, MergedTexture& merged, const World* preview = nullptr,
           Replay recording = {});
    Replay completed_replay(const std::string& set) const;
    bool watching() const { return playback; }
    bool running() const { return sprint; }
    bool finished() const { return playback ? cursor == replay.events.size() : solved || expired; }
    double tick_seconds() const { return replay.info.tickUs / 1e6; }
    usize targets() const { return info.gem_goal() ? pickups.total : shadow_count; }
    usize progress() const { return info.gem_goal() ? pickups.collected : matched; }
    void advance(double dt, double tick_duration, bool running);
    bool can_undo() const { return !expired && !history.empty(); }
    void undo();
    void input(bool running = false);
    void tick();
};
