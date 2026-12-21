#ifndef ATLAS_HPP_
#define ATLAS_HPP_

#include <cmath>

#include <raylib.h>
#include "typedef.hpp"

class Atlas {
private:
    const Texture2D atlas;
    const f32_2 tsize;
    const usize sprites;
    const usize cols;

    f32_4 id_to_rect(usize id) const {
        return { (id % cols) * tsize.x, static_cast<f32>(id / cols) * tsize.y, tsize.x, tsize.y };
    }

    usize max_sprites() const {
        return static_cast<usize>(atlas.width / tsize.x) * static_cast<usize>(atlas.height / tsize.y);
    }

public:
    Atlas(const char* atlas_file, f32_2 tile_size, usize sprites = 0) 
        : atlas(LoadTexture(atlas_file)), 
          tsize(tile_size),
          sprites((sprites == 0) ? max_sprites() : sprites), 
          cols(atlas.width / tsize.x) {}

    Atlas(const char* atlas_file, f32 tile_size, usize sprites = 0) 
        : atlas(LoadTexture(atlas_file)), 
          tsize({ tile_size, tile_size }),
          sprites((sprites == 0) ? max_sprites() : sprites), 
          cols(atlas.width / tsize.x) {}

    ~Atlas() { UnloadTexture(atlas); }

    // NOTE (TODO 1.1): destinations are snapped to the pixel grid so that upscaled
    // pixel art stays crisp. All tiles share the same integer camera offset, so
    // snapping keeps them aligned with each other.
    void draw(usize sprite_idx, f32_2 xy, f32 scale_x = 1.0f, f32 scale_y = 1.0f, Color tint = WHITE) const {
        DrawTexturePro(
            atlas, 
            id_to_rect(sprite_idx), 
            { std::round(xy.x), std::round(xy.y), std::round(tsize.x * scale_x), std::round(tsize.y * scale_y) },
            { 0.0f, 0.0f }, 
            0.0f, 
            tint
        );
    }

    void draw(usize sprite_idx, f32_4 dest) const {
        DrawTexturePro(
            atlas, 
            id_to_rect(sprite_idx), 
            { std::round(dest.x), std::round(dest.y), std::round(tsize.x * dest.width), std::round(tsize.y * dest.height) },
            { 0.0f, 0.0f }, 
            0.0f, 
            WHITE
        );
    }

    void set_filter(TextureFilter filter) const { SetTextureFilter(atlas, filter); }

    usize count() const { return sprites; }
    f32_2 tile_size() const { return tsize; }
    // Exposed for merged-texture construction and the static tile cache (TODO 3.2).
    const Texture2D& texture() const { return atlas; }
    int atlas_width() const { return atlas.width; }
    int atlas_height() const { return atlas.height; }
    usize atlas_cols() const { return cols; }
    f32_4 sprite_rect(usize id) const { return id_to_rect(id); }
};

#endif