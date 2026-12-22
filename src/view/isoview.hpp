#ifndef ISOVIEW_HPP_
#define ISOVIEW_HPP_

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>
#include "typedef.hpp"
#include "atlas.hpp"
#include "smoothcam.hpp"

// Bounding box of tile coordinates (inclusive), used to skip off-screen cells (TODO 2.1)
struct TileRange { i64 x0, x1, y0, y1; };

struct IsometricAtlas {
    Atlas& atlas;
    f32 tile_scale;
};

class IsometricView {
private:
    std::vector<IsometricAtlas> atlv;
    f32_2 viewport, position;
    SmoothCamera camera;
    Shader slide_shader;
    int slide_uniform;
    // The scene is always kept on the integer pixel grid: the camera position is
    // quantized by rounding the per-frame DELTA (Bresenham) and carrying the
    // fractional remainder. This keeps a straight staircase with an exact average
    // velocity instead of per-axis absolute rounding (the "zig-zag" of a decaying
    // exponential ease), and pairs with the exact tile lattice (to_isometric) so the
    // whole scene is a rigid body with no sub-pixel shimmer.
    f32_2 last_ideal{ 0.0f, 0.0f };
    f32_2 carry{ 0.0f, 0.0f };
    bool have_last = false;

    static Shader load_slide_shader() {
        // Slide the artwork behind its own stationary silhouette. The lower
        // edge follows the original pixel steps on both sides of the diamond.
        return LoadShaderFromMemory(nullptr,
#ifdef __EMSCRIPTEN__
            "#version 300 es\nprecision highp float;\n"
#else
            "#version 330\n"
#endif
            R"glsl(
            in vec2 fragTexCoord;
            in vec4 fragColor;
            uniform sampler2D texture0;
            uniform vec2 slide; // top of the atlas cell, vertical displacement
            out vec4 finalColor;
            void main() {
                vec2 source = fragTexCoord - vec2(0.0, slide.y);
                if (source.y < slide.x) discard;
                finalColor = texture(texture0, source) * fragColor;
                finalColor.a *= texture(texture0, fragTexCoord).a;
            }
        )glsl");
    }

public:
    IsometricView(f32_2 viewport, f32_2 position = { 0.0f, 0.0f })
        : viewport(viewport), position(position), camera(position),
          slide_shader(load_slide_shader()), slide_uniform(GetShaderLocation(slide_shader, "slide")) {}

    IsometricView(const IsometricView&) = delete;
    IsometricView& operator=(const IsometricView&) = delete;
    ~IsometricView() { UnloadShader(slide_shader); }

    usize load(Atlas& atlas, f32 tile_scale) {
        atlv.push_back({ atlas, tile_scale });
        return atlv.size() - 1;
    }

    // Accessors for the static tile cache (TODO 3.2): it needs the camera offset,
    // the per-atlas scale, and the atlas grid to place sprites and compute UVs.
    f32_2 get_position() const { return position; }
    usize atlas_count() const { return atlv.size(); }
    const IsometricAtlas& atlas(usize idx) const { return atlv[idx]; }
    f32 tile_scale(usize idx) const { return atlv[idx].tile_scale; }
    const Atlas& atlas_ref(usize idx) const { return atlv[idx].atlas; }

    f32_2 scaled_tile_size(usize atlas_idx) const {
        const auto& a = atlv[atlas_idx];
        const f32_2 size = a.atlas.tile_size();
        return {static_cast<f32>(std::round(double(size.x) * a.tile_scale)),
                static_cast<f32>(std::round(double(size.y) * a.tile_scale))};
    }

    // Screen-space origin (top vertex) of the tile at RAW grid position (x, y), not
    // including position. The intended on-screen tile size is rounded to an exact pixel
    // value and the math is done in double: tscale*tsize is inexact in float (e.g.
    // 100.0f/18.0f*18.0f = 99.999996f), which left a per-tile residue of up to ~5e-4 px
    // on every origin; during slow camera motion that residue made individual tiles cross
    // their 1-px snap threshold on separate frames (shiver). With an exact size every
    // origin lands on the 0.125-px lattice, so the scene is a perfectly rigid body.
    f32_2 to_isometric(f32 x, f32 y, usize atlas_idx) const {
        const auto size = scaled_tile_size(atlas_idx);
        const double tsx = size.x, tsy = size.y;
        return {
            static_cast<f32>((double)(x - y) * (tsx / 2.0) - tsx / 2.0),
            static_cast<f32>((double)(x + y) * (tsy / 4.0) - tsy / 4.0)
        };
    }

    // The player and floating items share the same half-block lift above the floor.
    static constexpr usize ANIMATED_ITEMS_ATLAS = 1, PLAYER_ATLAS = 3;
    static f32 sprite_lift(usize atlas_idx, f32 tile_height) {
        return atlas_idx == PLAYER_ATLAS || atlas_idx == ANIMATED_ITEMS_ATLAS ? tile_height * 0.25f : 0.f;
    }

    f32_2 sprite_origin(f32 x, f32 y, usize atlas_idx) const {
        f32_2 origin = to_isometric(x, y, atlas_idx);
        const auto& a = atlv[atlas_idx];
        origin.y -= sprite_lift(atlas_idx, std::round(a.atlas.tile_size().y * a.tile_scale));
        return origin;
    }

    void draw_tile(usize atlas_idx, usize sprite_idx, f32_2 xy, Color tint = WHITE) const {
        const f32 tscale = atlv[atlas_idx].tile_scale;
        const f32_2 tsize = atlv[atlas_idx].atlas.tile_size();

        f32_2 iso = sprite_origin(xy.x, xy.y, atlas_idx);
        iso.x += position.x;
        iso.y += position.y;

        if (iso.x < -(tscale * tsize.x) or iso.x > viewport.x + (tscale * tsize.x) or iso.y < -(tscale * tsize.y) or iso.y > viewport.y + (tscale * tsize.y))
            return;

        atlv[atlas_idx].atlas.draw(sprite_idx, iso, tscale, tscale, tint);
    }

    void draw_lowered(usize atlas_idx, usize tile, f32_2 xy, float lowered, Color tint = WHITE) const {
        const auto& atlas = atlas_ref(atlas_idx);
        const auto rect = atlas.sprite_rect(tile);
        const float rows = std::round(lowered * rect.height);
        const float slide[] = {rect.y / atlas.atlas_height(), rows / atlas.atlas_height()};
        BeginShaderMode(slide_shader);
        SetShaderValue(slide_shader, slide_uniform, slide, SHADER_UNIFORM_VEC2);
        draw_tile(atlas_idx, tile, xy, tint);
        EndShaderMode();
    }

    // Keep the scene on the pixel grid: it must move in uniform 1-px steps, never
    // with per-tile offsets (see to_isometric / Atlas::draw).
    void center_view_on(f32_2 pos, usize atlas_idx) {
        const f32_2 tsize = atlv[atlas_idx].atlas.tile_size();
        const f32 tscale = atlv[atlas_idx].tile_scale;
        const f32_2 iso = to_isometric(pos.x, pos.y, atlas_idx);

        // The camera eases continuously in world space; the rendered scene is a rigid
        // body (the lattice is exact, to_isometric), so every tile shares this offset.
        const f32 nx = viewport.x / 2.0f - iso.x - tscale * tsize.x / 2.0f;
        const f32 ny = viewport.y / 2.0f - iso.y - tscale * tsize.y / 2.0f;

        if (have_last) {
            // Round the per-frame DELTA and carry the remainder (Bresenham): a
            // diagonal ease renders as a straight 1-px staircase with an exact
            // average velocity.
            const f32 dx = nx - last_ideal.x, dy = ny - last_ideal.y;
            // A stationary axis must not alternate between +/- half a pixel of carry.
            const f32 sx = dx == 0 ? 0 : std::round(dx + carry.x);
            const f32 sy = dy == 0 ? 0 : std::round(dy + carry.y);
            carry.x = dx + carry.x - sx;
            carry.y = dy + carry.y - sy;
            position = { position.x + sx, position.y + sy };
        } else {
            // First frame: snap to the nearest integer pixel.
            position = { std::round(nx), std::round(ny) };
            carry = { 0.0f, 0.0f };
        }

        last_ideal = { nx, ny };
        have_last = true;
    }

    // NOTE (TODO 2.1): coarse inverse of to_isometric(). Given a padded screen-space
    // rectangle, returns the tile-space box that can intersect it. The per-tile cull in
    // draw_tile() remains as a safety net.
    TileRange visible_range(usize atlas_idx) const {
        const f32_2 tsize = atlv[atlas_idx].atlas.tile_size();
        const f32 tscale = atlv[atlas_idx].tile_scale;
        const f32 hw = tscale * tsize.x / 2.0f;  // half a tile's screen width
        const f32 qh = tscale * tsize.y / 4.0f;  // quarter a tile's screen height

        // A tile's sprite is 2x2 half-tiles (100x100 px) extending down-right from its
        // origin, and elevated stacks shift sprites up by up to ~5 tile-heights (250 px).
        // A tile can be visible iff its origin falls in this padded rectangle:
        //   x: (-2hw, viewport.x + 2hw)          (sprite width 2hw each side)
        //   y: (-4qh, viewport.y + 12qh + 2qh)   (sprite height 2qh below + elevation 10qh above)
        const f32 px0 = -2.0f * hw, px1 = viewport.x + 2.0f * hw;
        const f32 py0 = -4.0f * qh, py1 = viewport.y + 14.0f * qh;

        TileRange r{ std::numeric_limits<i64>::max(), std::numeric_limits<i64>::min(),
                     std::numeric_limits<i64>::max(), std::numeric_limits<i64>::min() };

        const f32 cs[4][2] = { { px0, py0 }, { px1, py0 }, { px0, py1 }, { px1, py1 } };
        for (i64 i = 0; i < 4; ++i) {
            // screen = (hw * (gx - gy - 1) + position.x, qh * (gx + gy - 1) + position.y)
            const f32 s = (cs[i][0] - position.x + hw) / hw;   // gx - gy
            const f32 t = (cs[i][1] - position.y + qh) / qh;   // gx + gy
            const f32 gx = (s + t) * 0.5f;
            const f32 gy = (t - s) * 0.5f;

            r.x0 = std::min(r.x0, static_cast<i64>(std::floor(gx)));
            r.x1 = std::max(r.x1, static_cast<i64>(std::ceil(gx)));
            r.y0 = std::min(r.y0, static_cast<i64>(std::floor(gy)));
            r.y1 = std::max(r.y1, static_cast<i64>(std::ceil(gy)));
        }

        return r;
    }

    void update_scale(f32 scale, usize atlas_idx) {
        for (IsometricAtlas& atlas : atlv)
            atlas.tile_scale *= scale;
        step_camera(0.0f, atlas_idx);
    }

    void update_camera(f32_2 pos, usize atlas_idx) { 
        camera.set({ camera.get().x + pos.x, camera.get().y + pos.y });
        step_camera(0.0f, atlas_idx);
    }

    void set_camera(f32_2 pos) { camera.set(pos); }
    void target_camera(f32_2 pos) { camera.target(pos); }
    // dt is the frame time in seconds; 0.0f means "recenter only, no camera motion".
    void step_camera(f32 dt, usize atlas_idx, f32 tiles_per_second = 0, f32 top_inset = 0) {
        // The ease must never crawl below ~1 screen px/frame: slower than that, 1-px
        // steps fall further and further apart (the sparse "staircase tail").
        // ~1 px/frame in world units = 1 / (px per tile / 2) — one world tile spans
        // 2*hw = tscale*tsize px horizontally but only hw per world unit on screen,
        // so 2/(tscale*tsize) ≈ 1 px/frame at any zoom.
        const IsometricAtlas& a = atlv[atlas_idx];
        const f32 floor_dist = 2.0f / (a.tile_scale * a.atlas.tile_size().x);
        // With exponential easing the steady tracking lag is speed / rate.
        // Reserve room above the lifted player for the HUD at high zoom.
        const auto size = scaled_tile_size(atlas_idx);
        const float headroom = viewport.y / 2 - top_inset - 0.75f * size.y;
        const float lag_y = std::max(1.f, std::min(viewport.y / 6, headroom));
        const float follow_rate = tiles_per_second *
            std::max((size.x / 2) / (viewport.x / 4), (size.y / 4) / lag_y);
        camera.step(dt, floor_dist, follow_rate);
        center_view_on(camera.get(), atlas_idx);
    }
};

#endif