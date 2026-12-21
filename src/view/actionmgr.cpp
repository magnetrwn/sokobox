#include "actionmgr.hpp"
#include <raylib.h>

constexpr static i64 DIR_OFFSETS[4][2] = {
    { 0, -1 }, { 1, 0 }, { -1, 0 }, { 0, 1 }
};

// Projected directions in DIR_OFFSETS order: upper right, lower right,
// upper left, lower left.
constexpr static KeyboardKey WASD_KEYS[] = {KEY_W, KEY_D, KEY_A, KEY_S};
constexpr static KeyboardKey WQAS_KEYS[] = {KEY_W, KEY_S, KEY_Q, KEY_A};

const KeyboardKey* movement_keys(MovementLayout layout) {
    return layout == MovementLayout::WQAS ? WQAS_KEYS : WASD_KEYS;
}

int ActionManager::step(bool running, int direction) {
    if (world.is_player_moving())
        return -1;

    const auto* keys = movement_keys(layout);
    for (int i = 0; i < 4; ++i) {
        if (direction < 0 ? !IsKeyDown(keys[i]) : direction != i)
            continue;

        const i64 dx = DIR_OFFSETS[i][0], dy = DIR_OFFSETS[i][1];
        const usize x = pl_x + dx, y = pl_y + dy;
        if (world.is_oob(x, y))
            continue;

        const f32_2 increment = {dx * INV_STEPS, dy * INV_STEPS};
        TargetField::Point pushed{-1, -1};
        WorldElement floor = world.get(x, y);
        // An adjacent robot always opposes a step into its own square.
        if (floor.has_robot())
            continue;
        if (floor.is_movable() or floor.is_walkable_movable_stack()) {
            const usize bx = x + dx, by = y + dy;
            if (world.is_oob(bx, by))
                continue;
            WorldElement destination = world.get(bx, by);
            if (!destination.empty() and !destination.is_walkable())
                continue;

            // Only the crate travels. Both underlying tiles stay visible.
            WorldElement crate = floor;
            if (floor.is_walkable_movable_stack())
                crate.erase_layer(0);
            floor.pop_end();
            world.set(x, y, floor);
            pushed = {int(bx), int(by)};
            destination.push_end(crate);
            world.move_tile(WorldTransition(
                {static_cast<f32>(x), static_cast<f32>(y)}, bx, by,
                increment, crate, destination, STEPS));
        } else if (!floor.player_can_enter()) {
            continue;
        }

        WorldElement origin = world.get(pl_x, pl_y);
        origin.pop_end();
        world.set(pl_x, pl_y, origin);
        if (robots)
            robots->step(world, {int(pl_x), int(pl_y)}, {int(x), int(y)}, pushed, STEPS);
        floor.push_end(El::PLAYER_IDLE());
        const auto sprite = El::PLAYER_MOVING(increment, running);
        world.move_player(WorldTransition(
            {static_cast<f32>(pl_x), static_cast<f32>(pl_y)}, x, y,
            increment, sprite, floor, STEPS));
        pl_x = x;
        pl_y = y;
        return i;
    }
    return -1;
}
