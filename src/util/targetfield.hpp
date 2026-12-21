#pragma once

#include <vector>
#include <stdexcept>

// Four-way navigation. Each cell retains all shortest first steps toward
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
    int choices(Point p) const { return contains(p) ? routes[index(p)].count : 0; }
    Point next(Point p, int choice = 0) const {
        if (choice < 0 || choice >= choices(p))
            return p;
        return p + directions[routes[index(p)].steps[choice]];
    }

private:
    static constexpr Point directions[] = {{0, -1}, {-1, 0}, {1, 0}, {0, 1}};
    struct Route {
        int distance = -1;
        int ring = -1;
        unsigned char count = 0;
        unsigned char steps[4]{};
    };
    int width = 0, height = 0;
    int index(Point p) const { return p.y * width + p.x; }
    std::vector<Cell> grid;
    std::vector<Route> routes;
    std::vector<std::vector<Point>> rings;
    std::vector<Point> queue;
};
