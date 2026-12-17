#pragma once
#include "world.hpp"
#include "theme.hpp"
#include "uisprite.hpp"

// A screen-space vignette. Only the atlas references are shared with gameplay.
class MenuScene {
    const IsometricView& iso;
    float distance = 0, end = 0, progress = 0;
    int dx = 1, dy = 1, lane = 0, crate = 0;

    void start(float w, float h, float tile) {
        dx = GetRandomValue(0, 1) ? 1 : -1;
        dy = GetRandomValue(0, 1) ? 1 : -1;
        lane = GetRandomValue(-2, 1);
        crate = GetRandomValue(El::MOVABLE_CRATE_RED().stacked_tiles[0],
                               El::MOVABLE_CRATE_BLANK().stacked_tiles[0]);

        // Travel in tile units from first contact with either viewport edge
        // until the trailing sprite clears the opposite edge.
        auto edge = [&](int direction, float centerY) {
            float vertical = direction > 0 ? h - centerY : centerY;
            return std::min(w / tile + 1, 4 * vertical / tile + 2);
        };
        float center = roundf(h / 2) + lane * tile / 2;
        distance = -1 - edge(-dy, center);
        end = edge(dy, center - IsometricView::sprite_lift(IsometricView::PLAYER_ATLAS, tile));
        progress = 0;
    }

  public:
    explicit MenuScene(const IsometricView& view) : iso(view) {}

    void draw(float w, float h, float dt) {
        const float tile = 16 * std::max(8.f, roundf(std::min(w, h) / 64));
        const float cx = roundf(w / 2), cy = roundf(h / 2);
        auto* draw = ImGui::GetWindowDrawList();
        // Draw only the lighter parity over the sky. Stars show through both.
        for (float y = cy - ceilf(cy / (tile / 2)) * tile / 2; y < h + tile / 4; y += tile / 2)
            for (float x = cx - ceilf(cx / tile) * tile; x < w + tile / 2; x += tile)
                draw->AddQuadFilled({x, y - tile / 4}, {x + tile / 2, y}, {x, y + tile / 4},
                                    {x - tile / 2, y}, theme::skin.diamond);

        const float step = dt * 2.4f;
        distance += step;
        progress += step;
        if (distance >= end)
            start(w, h, tile);
        const float x = cx + distance * dx * tile / 2;
        const float y = cy + lane * tile / 2 + distance * dy * tile / 4;
        const auto walk = El::PLAYER_MOVING({float(dx), 0}, false);
        const int pose = int(progress * 2) % walk.animation_steps[0];
        const ImU32 tint = IM_COL32(218, 218, 218, 255);
        auto player = [&] {
            ui_sprite(iso.atlas_ref(IsometricView::PLAYER_ATLAS), walk.stacked_tiles[0] + pose,
                      x, y - IsometricView::sprite_lift(IsometricView::PLAYER_ATLAS, tile), tile, tint);
        };
        draw->AddCallback(ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest, nullptr);
        if (dy > 0)
            player();
        ui_sprite(iso.atlas_ref(0), crate, x + dx * tile / 2, y + dy * tile / 4, tile, tint);
        if (dy < 0)
            player();
        draw->AddCallback(ImGui::GetPlatformIO().DrawCallback_SetSamplerLinear, nullptr);
    }
};
