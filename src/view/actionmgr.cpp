#include "actionmgr.hpp"
#include <raylib.h>

constexpr static i64 DIR_OFFSETS[4][2] = {
    { 0, -1 }, { 1, 0 }, { -1, 0 }, { 0, 1 }
};

constexpr static KeyboardKey DIR_KEYS[4] = {
    KEY_W, KEY_D, KEY_A, KEY_S
};

void ActionManager::step() {
    if (world.is_player_moving())
        return;

    for (usize i = 0; i < 4; ++i) {
        if (!IsKeyDown(DIR_KEYS[i]))
            continue;

        const i64 dx = DIR_OFFSETS[i][0], dy = DIR_OFFSETS[i][1];
        const usize x = pl_x + dx, y = pl_y + dy;
        if (world.is_oob(x, y))
            continue;

        const f32_2 increment = {dx * INV_STEPS, dy * INV_STEPS};
        WorldElement floor = world.get(x, y);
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
                crate.pop_front();
            floor.pop_end();
            world.set(x, y, floor);
            destination.push_end(crate);
            world.move_tile(WorldTransition(
                {static_cast<f32>(x), static_cast<f32>(y)}, bx, by,
                increment, crate, destination, STEPS));
        } else if (!floor.empty() and !floor.is_walkable()) {
            continue;
        }

        WorldElement origin = world.get(pl_x, pl_y);
        origin.pop_end();
        world.set(pl_x, pl_y, origin);
        floor.push_end(El::PLAYER_IDLE());
        const auto sprite = IsKeyDown(KEY_LEFT_SHIFT) ? El::PLAYER_MOVE_FAST()
            : (i < 2 ? El::PLAYER_MOVE_UP_RIGHT() : El::PLAYER_MOVE_DOWN_LEFT());
        world.move_player(WorldTransition(
            {static_cast<f32>(pl_x), static_cast<f32>(pl_y)}, x, y,
            increment, sprite, floor, STEPS));
        pl_x = x;
        pl_y = y;
        break;
    }
}
