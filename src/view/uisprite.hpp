#pragma once
#include "atlas.hpp"
#include <imgui.h>

inline void ui_sprite(const Atlas& atlas, int id, float x, float y, float size, ImU32 tint = IM_COL32_WHITE) {
    auto src = atlas.sprite_rect(id);
    float w = atlas.atlas_width(), h = atlas.atlas_height();
    x = roundf(x - size / 2);
    y = roundf(y - size / 2);
    ImGui::GetWindowDrawList()->AddImage((ImTextureID)atlas.texture().id, {x, y}, {x + size, y + size},
                                      {src.x / w, src.y / h},
                                      {(src.x + src.width) / w, (src.y + src.height) / h}, tint);
}
