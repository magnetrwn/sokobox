#pragma once
#include "atlas.hpp"
#include "world.hpp"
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

inline int item_frame() {
    static const float tick = util::cfg_f32("Settings.Timing", "LOOP_ANIMATION_STEP_TRIG");
    return tick > 0 ? int(GetTime() / tick) % Pickup::frames : 0;
}
