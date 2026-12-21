#include "movement.hpp"
#include <cstdlib>
#include <tuple>

using Cell = TargetField::Cell;

static bool adjacent(TargetField::Point a, TargetField::Point b) {
    return std::abs(a.x - b.x) + std::abs(a.y - b.y) == 1;
}

void RobotMovement::step(World& world, Point origin, Point player, Point pushed, usize steps) {
    width = int(world.width());
    field.reset(width, int(world.height()));
    occupants.assign(world.size(), -1);
    bodies.clear();
    intents.clear();
    for (int y = 0; y < int(world.height()); ++y) {
        for (int x = 0; x < width; ++x) {
            const Point p{x, y};
            // In-flight player and crate destinations are not in World yet.
            if (p == player || p == pushed)
                continue;
            const auto& cell = world.get_ref(x, y);
            const bool robot = cell.has_robot();
            // A robot already guarding an exit stays put. Leave its square
            // blocked so the others can't route through it or push it away.
            if (robot && adjacent(p, player))
                continue;
            if (robot || cell.is_movable() || cell.is_walkable_movable_stack()) {
                auto sprite = cell;
                if (sprite.stack_size() > 1)
                    sprite.erase_layer(0);
                occupant(p) = int(bodies.size());
                bodies.push_back({p, p, sprite});
                field.set(p, robot ? Cell::Open : Cell::Pushable);
            } else if (cell.empty() || cell.is_walkable()) {
                field.set(p, Cell::Open);
            }
        }
    }

    // The destination is blocked, so the nearest targets are its exits.
    field.build(player);
    for (int id = 0; id < int(bodies.size()); ++id) {
        const auto& body = bodies[id];
        if (!body.sprite.is_robot())
            continue;
        const Point p = body.start;
        if (field.choices(p))
            intents.push_back({id, field.distance(p), field.choices(p)});
    }
    // Move the front of a line first. At equal distance, give robots with
    // fewer routes first pick, then break ties in board order for replays.
    std::sort(intents.begin(), intents.end(), [](const MoveIntent& a, const MoveIntent& b) {
        return std::tie(a.distance, a.choices, a.body) < std::tie(b.distance, b.choices, b.body);
    });
    for (const auto& intent : intents)
        resolve(intent, origin);
    animate(world, steps);
}

void RobotMovement::resolve(const MoveIntent& intent, Point origin) {
    auto& robot = bodies[intent.body];
    Point to = robot.position;
    // Evaluate occupancy after earlier moves. Prefer a free square over a
    // push, then the player's vacated square over other equal routes.
    auto priority = [&](Point p) {
        return std::pair{occupant(p) < 0, p == origin};
    };
    for (int i = 0; i < intent.choices; ++i) {
        const Point delta = field.next(robot.start, i) - robot.start;
        const Point candidate = robot.position + delta;
        if (field.get(candidate) == Cell::Blocked)
            continue;
        if (occupant(candidate) >= 0) {
            const Point beyond = candidate + delta;
            if (field.get(beyond) == Cell::Blocked || occupant(beyond) >= 0)
                continue;
        }
        if (to == robot.position || priority(candidate) > priority(to))
            to = candidate;
    }
    if (to == robot.position)
        return;

    const int other = occupant(to);
    if (other >= 0) {
        const Point beyond = to + (to - robot.position);
        bodies[other].position = beyond;
        occupant(beyond) = other;
    }
    occupant(robot.position) = -1;
    occupant(to) = intent.body;
    robot.position = to;
}

void RobotMovement::animate(World& world, usize steps) const {
    // Clear all departing bodies before composing any destination stacks.
    // A robot pushed back to its starting square has no visible transition.
    for (const auto& body : bodies) {
        if (body.start == body.position)
            continue;
        auto floor = world.get(body.start.x, body.start.y);
        floor.pop_end();
        world.set(body.start.x, body.start.y, floor);
    }
    for (const auto& body : bodies) {
        if (body.start == body.position)
            continue;
        const auto to = body.position;
        auto end = world.get(to.x, to.y);
        end.push_end(body.sprite);
        const Point delta = to - body.start;
        const f32_2 increment{float(delta.x) / steps, float(delta.y) / steps};
        auto moving = body.sprite;
        if (moving.is_robot())
            moving.stacked_tiles[0] = El::PLAYER_MOVING(increment, false).stacked_tiles[0];
        world.move_tile(WorldTransition({float(body.start.x), float(body.start.y)}, to.x, to.y,
                                        increment, moving, end, steps));
    }
}
