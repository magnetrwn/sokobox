// Standalone test for the static tile cache math (TODO 3.2 draft).
// Replicates the key formulas without linking raylib.
// Build: g++ -std=c++11 -Wall -Wextra -Wpedantic -o test_static_cache static_cache_test.cpp && ./test_static_cache

#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

using f32 = float;
using i64 = long long;
using usize = unsigned long long;

// Replicate IsometricView::to_isometric (double-precision lattice).
struct IsoTest {
    f32 tsize_x, tsize_y, tscale;
    
    void init(f32 tsize, f32 scale) {
        tsize_x = tsize; tsize_y = tsize; tscale = scale;
    }
    
    // Returns (iso_x, iso_y) without camera.
    void to_isometric(f32 x, f32 y, f32 &out_x, f32 &out_y) const {
        double tsx = std::round((double)tsize_x * (double)tscale);
        double tsy = std::round((double)tsize_y * (double)tscale);
        out_x = (f32)((double)(x - y) * (tsx / 2.0) - tsx / 2.0);
        out_y = (f32)((double)(x + y) * (tsy / 4.0) - tsy / 4.0);
    }
};

// Replicate the quad emission.
struct Vertex {
    f32 px, py, u, v;
    unsigned char r, g, b, a;
};
static_assert(sizeof(Vertex) == 20, "Vertex must be 20 bytes");

struct MergedTest {
    int merged_width, merged_height;
    int offset_x[8];
    int count;
};

struct f32_4 { f32 x, y, width, height; };

void emit_quad(const IsoTest &iso, f32_4 rect,
               f32 gx, f32 gy, const MergedTest &merged, int ox,
               std::vector<Vertex> &verts) {
    f32 iso_x, iso_y;
    iso.to_isometric(gx, gy, iso_x, iso_y);
    f32 px = (f32)std::round(iso_x);
    f32 py = (f32)std::round(iso_y);
    f32 sx = (f32)std::round(iso.tsize_x * iso.tscale);
    f32 sy = (f32)std::round(iso.tsize_y * iso.tscale);
    
    float mw = (float)merged.merged_width;
    float mh = (float)merged.merged_height;
    float u0 = (float)(ox + (int)rect.x) / mw;
    float v0 = (float)(int)rect.y / mh;
    float u1 = (float)(ox + (int)(rect.x + rect.width)) / mw;
    float v1 = (float)(int)(rect.y + rect.height) / mh;
    
    // Two CCW triangles (triangle list): TL BL BR, TL BR TR
    verts.push_back({px, py,     u0, v0, 255,255,255,255});
    verts.push_back({px, py + sy, u0, v1, 255,255,255,255});
    verts.push_back({px + sx, py + sy, u1, v1, 255,255,255,255});
    verts.push_back({px, py,     u0, v0, 255,255,255,255});
    verts.push_back({px + sx, py + sy, u1, v1, 255,255,255,255});
    verts.push_back({px + sx, py, u1, v0, 255,255,255,255});
}

int main() {
    int passed = 0, failed = 0;
    auto check = [&](bool cond, const char *msg) {
        if (cond) { ++passed; }
        else { ++failed; printf("FAIL: %s\n", msg); }
    };
    
    // --- Test 1: to_isometric lattice (18px tiles, scale 100/18) ---
    {
        IsoTest iso;
        iso.init(18.0f, 100.0f / 18.0f);
        
        f32 ix, iy;
        iso.to_isometric(0, 0, ix, iy);
        check(std::abs(ix - (-50.0f)) < 0.01f, "tile(0,0) x = -50");
        check(std::abs(iy - (-25.0f)) < 0.01f, "tile(0,0) y = -25");
        
        iso.to_isometric(1, 0, ix, iy);
        check(std::abs(ix - 0.0f) < 0.01f, "tile(1,0) x = 0");
        check(std::abs(iy - 0.0f) < 0.01f, "tile(1,0) y = 0");
        
        iso.to_isometric(0, 1, ix, iy);
        check(std::abs(ix - (-100.0f)) < 0.01f, "tile(0,1) x = -100");
        check(std::abs(iy - 0.0f) < 0.01f, "tile(0,1) y = 0");
        
        iso.to_isometric(1, 1, ix, iy);
        check(std::abs(ix - (-50.0f)) < 0.01f, "tile(1,1) x = -50");
        check(std::abs(iy - 25.0f) < 0.01f, "tile(1,1) y = 25");
    }
    
    // --- Test 2: elevation shift ---
    // Elevating by 1 in grid space (-1, -1) shifts screen y by -tsy/2 = -50px.
    {
        IsoTest iso;
        iso.init(18.0f, 100.0f / 18.0f);
        
        f32 x0, y0, x1, y1;
        iso.to_isometric(5, 5, x0, y0);
        iso.to_isometric(5 - 1, 5 - 1, x1, y1);  // elevated by 1
        
        check(std::abs(x0 - x1) < 0.01f, "elevation: x unchanged");
        check(std::abs((y0 - y1) - 50.0f) < 0.01f, "elevation: y shifts up by 50px");
    }
    
    // --- Test 3: UV calculation ---
    {
        // Sprite 5 in graphics atlas (18px tiles, 5 cols):
        // col = 5 % 5 = 0, row = 5 / 5 = 1
        // rect = (0, 18, 18, 18)
        float mw = 604.0f, mh = 480.0f;
        float u0 = (0 + 0) / mw;
        float v0 = 18 / mh;
        float u1 = (0 + 18) / mw;
        float v1 = (18 + 18) / mh;
        
        check(std::abs(u0 - 0.0f) < 0.001f, "UV u0 = 0");
        check(std::abs(v0 - 18.0f/480.0f) < 0.001f, "UV v0 = 18/480");
        check(std::abs(u1 - 18.0f/604.0f) < 0.001f, "UV u1 = 18/604");
        check(std::abs(v1 - 36.0f/480.0f) < 0.001f, "UV v1 = 36/480");
        
        // Sprite 0 in a_items atlas (32px tiles, offset 92):
        // rect = (0, 0, 32, 32)
        u0 = (92 + 0) / mw;
        v0 = 0 / mh;
        u1 = (92 + 32) / mw;
        v1 = 32 / mh;
        
        check(std::abs(u0 - 92.0f/604.0f) < 0.001f, "UV a_items u0 = 92/604");
        check(std::abs(v0) < 0.001f, "UV a_items v0 = 0");
        check(std::abs(u1 - 124.0f/604.0f) < 0.001f, "UV a_items u1 = 124/604");
        check(std::abs(v1 - 32.0f/480.0f) < 0.001f, "UV a_items v1 = 32/480");
    }
    
    // --- Test 4: quad winding (TL, BL, BR, TR) ---
    {
        IsoTest iso;
        iso.init(18.0f, 100.0f / 18.0f);
        MergedTest merged;
        merged.merged_width = 604; merged.merged_height = 480;
        merged.offset_x[0] = 0; merged.count = 1;
        
        f32_4 rect = {0, 0, 18, 18};
        std::vector<Vertex> verts;
        emit_quad(iso, rect, 1.0f, 0.0f, merged, 0, verts);
        
        check(verts.size() == 6, "quad has 6 vertices (two triangles)");
        if (verts.size() == 6) {
            // TL should be at to_isometric(1,0) = (0, 0)
            check(std::abs(verts[0].px - 0.0f) < 0.01f, "TL.x = 0");
            check(std::abs(verts[0].py - 0.0f) < 0.01f, "TL.y = 0");
            // BL should be at (0, sy)
            check(std::abs(verts[1].px - 0.0f) < 0.01f, "BL.x = 0");
            check(std::abs(verts[1].py - 100.0f) < 0.01f, "BL.y = 100");
            // BR should be at (sx, sy)
            check(std::abs(verts[2].px - 100.0f) < 0.01f, "BR.x = 100");
            check(std::abs(verts[2].py - 100.0f) < 0.01f, "BR.y = 100");
            // Second triangle restarts at TL
            check(std::abs(verts[3].px - 0.0f) < 0.01f, "TL2.x = 0");
            check(std::abs(verts[3].py - 0.0f) < 0.01f, "TL2.y = 0");
            // and BR
            check(std::abs(verts[4].px - 100.0f) < 0.01f, "BR2.x = 100");
            check(std::abs(verts[4].py - 100.0f) < 0.01f, "BR2.y = 100");
            // TR should be at (sx, 0)
            check(std::abs(verts[5].px - 100.0f) < 0.01f, "TR.x = 100");
            check(std::abs(verts[5].py - 0.0f) < 0.01f, "TR.y = 0");
        }
    }
    
    // --- Test 5: vertex size ---
    check(sizeof(Vertex) == 20, "Vertex is 20 bytes");
    
    printf("%d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
