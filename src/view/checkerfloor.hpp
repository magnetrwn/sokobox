#pragma once

#include "isoview.hpp"
#include <rlgl.h>

// One texture pixel per board cell. The GPU repeats the same four pixels
// across the projected board, independent of the static sprite cache.
class CheckerFloor {
    Texture2D texture;
    Color dark, light;

public:
    CheckerFloor(Color dark, Color light) : dark(dark), light(light) {
        Color pixels[] = {dark, light, light, dark};
        texture = LoadTextureFromImage({pixels, 2, 2, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8});
        SetTextureWrap(texture, TEXTURE_WRAP_REPEAT);
        SetTextureFilter(texture, TEXTURE_FILTER_POINT);
    }

    CheckerFloor(const CheckerFloor&) = delete;
    CheckerFloor& operator=(const CheckerFloor&) = delete;
    ~CheckerFloor() { UnloadTexture(texture); }

    void set_colors(Color nextDark, Color nextLight) {
        if (ColorToInt(dark) == ColorToInt(nextDark) && ColorToInt(light) == ColorToInt(nextLight))
            return;
        dark = nextDark;
        light = nextLight;
        Color pixels[] = {dark, light, light, dark};
        UpdateTexture(texture, pixels);
    }

    void draw(const IsometricView& view, usize width, usize height) const {
        const auto size = view.scaled_tile_size(0);
        const auto camera = view.get_position();
        // The back corner is a quarter tile below the camera origin.
        auto corner = [&](float x, float y) {
            rlTexCoord2f(x / 2, y / 2);
            rlVertex2f(camera.x + (x - y) * size.x / 2, camera.y + (x + y + 1) * size.y / 4);
        };
        rlSetTexture(texture.id);
        rlBegin(RL_QUADS);
        rlColor4ub(255, 255, 255, 255);
        corner(0, 0);
        corner(0, height);
        corner(width, height);
        corner(width, 0);
        rlEnd();
        rlSetTexture(0);
    }
};
