#pragma once
#include <algorithm>
#include <cmath>

// Store only the visible zoom. Opposite wheel steps undo each other.
inline float wheel_zoom(float current, float wheel, float step, float minimum, float maximum) {
    return std::min(maximum, std::max(minimum, current * std::pow(step, wheel)));
}
