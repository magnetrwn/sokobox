#include "targetfield.hpp"
#include <algorithm>
#include <cstdlib>
#include <limits>

void TargetField::reset(int w, int h) {
    if (w <= 0 || h <= 0 || w > std::numeric_limits<int>::max() / h)
        throw std::invalid_argument("Invalid field size");
    width = w;
    height = h;
    grid.assign(width * height, Cell::Blocked);
    routes.assign(grid.size(), {});
    rings.resize(width - 1 + height);
}

void TargetField::build(Point target) {
    if (!contains(target))
        throw std::invalid_argument("Target outside field");
    std::fill(routes.begin(), routes.end(), Route{});
    for (auto& ring : rings)
        ring.clear();
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (get({x, y}) != Cell::Blocked)
                rings[std::abs(x - target.x) + std::abs(y - target.y)].push_back({x, y});

    // Flood backwards from the target first. In enclosed areas, seed all
    // equally close alternatives together. Each cell enters the queue once,
    // even when a push makes an edge traversable in only one direction.
    for (int radius = 0; radius < int(rings.size()); ++radius) {
        queue.clear();
        for (Point seed : rings[radius]) {
            auto& route = routes[index(seed)];
            if (route.distance < 0) {
                route = {0, radius};
                queue.push_back(seed);
            }
        }
        for (std::size_t head = 0; head < queue.size(); ++head) {
            const Point current = queue[head];
            const int steps = distance(current) + 1;
            for (unsigned char i = 0; i < 4; ++i) {
                const Point delta = directions[i];
                const Point from = current - delta;
                if (get(from) == Cell::Blocked)
                    continue;
                if (get(current) == Cell::Pushable && get(current + delta) != Cell::Open)
                    continue;
                auto& route = routes[index(from)];
                if (route.distance < 0) {
                    route = {steps, radius};
                    queue.push_back(from);
                }
                // A later fallback ring may be just as few steps away but
                // would leave the robot farther from the actual target.
                if (route.ring == radius && route.distance == steps)
                    route.steps[route.count++] = i;
            }
        }
    }
}
