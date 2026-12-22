#ifndef INPUTMGR_HPP_
#define INPUTMGR_HPP_

#include <raylib.h>
#include "typedef.hpp"
#include "movement.hpp"
#include <optional>

enum class MovementLayout { WASD, WQAS };

const KeyboardKey* movement_keys(MovementLayout layout);

class ActionManager {
private:
    const usize STEPS;
    const f32 INV_STEPS;

    World& world;
    std::optional<RobotMovement> robots;
    usize pl_x = 0, pl_y = 0;

public:
    MovementLayout layout = MovementLayout::WASD;

    ActionManager(World& world, usize steps = 0)
        : STEPS(steps ? steps : util::cfg_f32("Settings.Timing", "ACTION_STEPS")),
          INV_STEPS(1.0f / static_cast<f32>(STEPS)),
          world(world) {}

    // Undo restores the player sprite as part of the original tile stack.
    void restore_position(usize x, usize y) {
        pl_x = x;
        pl_y = y;
    }
    void set(usize x, usize y) {
        restore_position(x, y);
        if (std::any_of(world.data(), world.data() + world.size(),
                        [](const WorldElement& cell) { return cell.has_robot(); }))
            robots.emplace();
        auto cell = world.get(x, y);
        if (!cell.player_can_enter()) cell = WorldElement();
        cell.push_end(El::PLAYER_IDLE());
        world.set(x, y, cell);
    }
    f32 tiles_per_tick() const { return INV_STEPS; }
    usize get_x() const { return pl_x; }
    usize get_y() const { return pl_y; }

    usize steps() const { return STEPS; }
    // Return the accepted world direction. Playback supplies one instead of polling keys.
    int step(bool running = false, int direction = -1);
};

#endif