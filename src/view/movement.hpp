#pragma once
#include "targetfield.hpp"
#include "world.hpp"

// Scratch storage only. Reconstruct occupancy from the board on each turn so
// Undo and Nitro never need a separate list of live robots.
class RobotMovement {
    using Point = TargetField::Point;
    struct Body {
        Point start{}, position{};
        WorldElement sprite;
    };
    struct MoveIntent {
        int body;
        int distance;
        int choices;
    };
    TargetField field;
    std::vector<Body> bodies;
    std::vector<MoveIntent> intents;
    std::vector<int> occupants;
    int width = 0;
    int& occupant(Point p) { return occupants[p.y * width + p.x]; }
    void resolve(const MoveIntent& intent, Point origin);
    void animate(World& world, usize steps) const;

public:
    void step(World& world, Point origin, Point player, Point pushed, usize steps);
};
