// Standalone check of the TODO 2.1 visible_range math + new World::draw loop bounds.
// Replicates the exact formulas from isoview.hpp / world.cpp.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

typedef long i64;

struct TileRange { i64 x0, x1, y0, y1; };

// isoview.hpp visible_range (atlas 0: hw = 50, qh = 25 for TILES_SCALE=100)
static TileRange visible_range(float viewport_w, float viewport_h, float px, float py, float hw = 50.0f, float qh = 25.0f) {
    const float px0 = -2.0f * hw, px1 = viewport_w + 2.0f * hw;
    const float py0 = -4.0f * qh, py1 = viewport_h + 14.0f * qh;
    TileRange r{ std::numeric_limits<i64>::max(), std::numeric_limits<i64>::min(),
                 std::numeric_limits<i64>::max(), std::numeric_limits<i64>::min() };
    const float cs[4][2] = { { px0, py0 }, { px1, py0 }, { px0, py1 }, { px1, py1 } };
    for (int i = 0; i < 4; ++i) {
        const float s = (cs[i][0] - px + hw) / hw;
        const float t = (cs[i][1] - py + qh) / qh;
        const float gx = (s + t) * 0.5f;
        const float gy = (t - s) * 0.5f;
        r.x0 = std::min(r.x0, (i64)std::floor(gx));
        r.x1 = std::max(r.x1, (i64)std::ceil(gx));
        r.y0 = std::min(r.y0, (i64)std::floor(gy));
        r.y1 = std::max(r.y1, (i64)std::ceil(gy));
    }
    return r;
}

// forward transform: tile (gx,gy) top-left screen point (isoview to_isometric + position)
static void fwd(float gx, float gy, float &sx, float &sy, float px, float py, float hw = 50.0f, float qh = 25.0f) {
    sx = hw * (gx - gy - 1.0f) + px;
    sy = qh * (gx + gy - 1.0f) + py;
}

static int failures = 0;

int main() {
    const float W = 576, H = 432;
    const i64 w = 60, h = 60;

    // --- 1. inverse transform round-trips the forward transform ---
    for (i64 gx = -5; gx <= 70; ++gx)
        for (i64 gy = -5; gy <= 70; ++gy) {
            float sx, sy; fwd((float)gx, (float)gy, sx, sy, 288.0f, 275.0f);
            const float s = (sx - 288.0f + 50.0f) / 50.0f;
            const float t = (sy - 275.0f + 25.0f) / 25.0f;
            if (std::abs((s + t) * 0.5f - (float)gx) > 1e-3f or std::abs((t - s) * 0.5f - (float)gy) > 1e-3f) {
                std::printf("FAIL roundtrip (%ld,%ld)\n", gx, gy); ++failures;
            }
        }

    // --- 2. every tile that can be visible is inside the box; box is tight ---
    // a tile can be visible if its 100x100 sprite rect (plus up to ~5 tiles of
    // elevation upward) intersects the screen; the padded rect in visible_range is
    // exactly that superset, so: tile origin inside padded rect => tile in box.
    for (i64 trial = 0; trial < 20000; ++trial) {
        float px = (float)(rand() % 4000 - 1000);
        float py = (float)(rand() % 3000 - 500);
        const TileRange v = visible_range(W, H, px, py);
        const i64 x0 = std::max<i64>(0, v.x0), x1 = std::min<i64>(w - 1, v.x1);
        const i64 y0 = std::max<i64>(0, v.y0), y1 = std::min<i64>(h - 1, v.y1);

        for (i64 x = 0; x < w; ++x)
            for (i64 y = 0; y < h; ++y) {
                float sx, sy; fwd((float)x, (float)y, sx, sy, px, py);
                // exact model: sprite rect [sx, sx+100) x [sy-e, sy+100-e), e = 50 * up_count,
                // up_count in {0..5} (elevation shifts 50px per stacked tile). Visible iff
                // the rect strictly overlaps the screen [0,W) x [0,H) for some elevation.
                bool can_show = false;
                if (sx < W and sx + 100.0f > 0.0f)
                    for (int up = 0; up <= 5; ++up) {
                        const float top = sy - 50.0f * up, bottom = sy + 100.0f - 50.0f * up;
                        if (top < H and bottom > 0.0f) { can_show = true; break; }
                    }
                const bool in_box = x >= x0 and x <= x1 and y >= y0 and y <= y1;
                if (can_show and !in_box) { std::printf("FAIL cull px=%g py=%g tile (%ld,%ld)\n", px, py, x, y); ++failures; if (failures > 5) return 1; }
            }
    }

    // --- 3. new loop visits tiles in the same relative painter's order as the old loop ---
    {
        float px = 288, py = 275;
        const TileRange v = visible_range(W, H, px, py);
        const i64 x0 = std::max<i64>(0, v.x0), x1 = std::min<i64>(w - 1, v.x1);
        const i64 y0 = std::max<i64>(0, v.y0), y1 = std::min<i64>(h - 1, v.y1);
        std::vector<i64> old_order, new_order;
        for (i64 sum = 0; sum < w + h - 1; ++sum)
            for (i64 x = 0; x < w; ++x) { i64 y = sum - x; if (y >= 0 and y < h) old_order.push_back(y * w + x); }
        for (i64 sum = x0 + y0; sum <= x1 + y1; ++sum)
            for (i64 x = std::max<i64>(x0, sum - y1); x <= std::min<i64>(x1, sum - y0); ++x)
                new_order.push_back((sum - x) * w + x);
        // new order must be a subsequence of old order (same relative order, no dups)
        size_t i = 0;
        for (i64 t : new_order) {
            while (i < old_order.size() and old_order[i] != t) ++i;
            if (i == old_order.size()) { std::printf("FAIL order at %ld\n", t); ++failures; break; }
            ++i;
        }
        for (size_t a = 1; a < new_order.size(); ++a)
            if (new_order[a] == new_order[a-1]) { std::printf("FAIL dup %ld\n", new_order[a]); ++failures; }
        std::printf("old loop: %zu tiles, new loop: %zu tiles\n", old_order.size(), new_order.size());
    }

    // --- 4. degenerate: box fully outside the level => empty loop ---
    {
        const TileRange v = visible_range(W, H, 100000.0f, 100000.0f);
        const i64 x0 = std::max<i64>(0, v.x0), x1 = std::min<i64>(w - 1, v.x1);
        const i64 y0 = std::max<i64>(0, v.y0), y1 = std::min<i64>(h - 1, v.y1);
        i64 count = 0;
        for (i64 sum = x0 + y0; sum <= x1 + y1; ++sum)
            for (i64 x = std::max<i64>(x0, sum - y1); x <= std::min<i64>(x1, sum - y0); ++x) ++count;
        if (count != 0) { std::printf("FAIL degenerate count=%ld\n", count); ++failures; }
    }

    std::printf(failures ? "FAILED (%d)\n" : "ALL PASSED\n", failures);
    return failures ? 1 : 0;
}
