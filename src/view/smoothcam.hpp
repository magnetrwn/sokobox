#ifndef SMOOTHCAM_HPP_
#define SMOOTHCAM_HPP_

#include <cmath>

#include "typedef.hpp"
#include "util.hpp"

class SmoothCamera {
private:
    // NOTE (TODO 1.3): frame-rate independent exponential ease.
    const f32 DEAD_DIST;
    const f32 EASE_RATE;
    f32_2 current_pos;
    f32_2 target_pos;

public:
    SmoothCamera(f32_2 pos) 
        : DEAD_DIST(0.002f),
          EASE_RATE(1.2f),
          current_pos(pos), 
          target_pos(pos) {}

    f32_2 get() const { return current_pos; }
    void set(f32_2 pos) { current_pos = pos; target_pos = pos; }
    void target(f32_2 pos) { target_pos = pos; }

    // dt is the frame time in seconds; behavior is identical at any frame rate.
    // floor_dist (world units, optional): per-frame minimum step at the reference
    // 60 FPS (0 = pure exponential). It is converted to a distance for this frame
    // (floor_dist * 60 * dt), i.e. a constant minimum speed, so it stays
    // frame-rate independent. Keeps a pixel-snapped render from stalling into
    // sparse, ever-further-apart 1-px hops.
    void step(f32 dt, f32 floor_dist = 0.0f, f32 follow_rate = 0.0f) {
        const f32_2 diff = { target_pos.x - current_pos.x, target_pos.y - current_pos.y };
        const f32 dist2 = diff.x * diff.x + diff.y * diff.y;

        if (dist2 > DEAD_DIST * DEAD_DIST) {
            const f32 dist = std::sqrt(dist2);
            f32 max_step = dist * (1.0f - std::exp(-std::max(EASE_RATE, follow_rate) * dt));
            if (floor_dist > 0.0f) {
                const f32 floor_step = floor_dist * 60.0f * dt;
                if (max_step < floor_step)
                    max_step = floor_step;
            }
            if (max_step > dist)
                max_step = dist;
            current_pos.x += diff.x * (max_step / dist);
            current_pos.y += diff.y * (max_step / dist);
        }
    }
};

#endif
