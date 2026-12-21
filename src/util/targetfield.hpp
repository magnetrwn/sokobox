#pragma once

#include <vector>
#include <stdexcept>

// Four-way navigation. Each cell points one step along a shortest route to
// the reachable location nearest the target (Manhattan distance).
class TargetField {
public:
    struct Point {
        int x, y;
        bool operator==(Point other) const { return x == other.x && y == other.y; }
        bool operator!=(Point other) const { return !(*this == other); }
        Point operator+(Point delta) const { return {x + delta.x, y + delta.y}; }
        Point operator-(Point other) const { return {x - other.x, y - other.y}; }
    };
    enum class Cell { Blocked, Open, Pushable };

    void reset(int width, int height);
    bool contains(Point p) const { return p.x >= 0 && p.y >= 0 && p.x < width && p.y < height; }
    void set(Point p, Cell cell) {
        if (!contains(p))
            throw std::out_of_range("Cell outside field");
        grid[index(p)] = cell;
    }
    Cell get(Point p) const { return contains(p) ? grid[index(p)] : Cell::Blocked; }
    void build(Point target);
    int distance(Point p) const { return contains(p) ? routes[index(p)].distance : -1; }
    Point next(Point p) const { return distance(p) > 0 ? routes[index(p)].next : p; }

private:
    struct Route {
        int distance = -1;
        Point next{};
    };
    int width = 0, height = 0;
    int index(Point p) const { return p.y * width + p.x; }
    std::vector<Cell> grid;
    std::vector<Route> routes;
    std::vector<std::vector<Point>> rings;
    std::vector<Point> queue;
};
