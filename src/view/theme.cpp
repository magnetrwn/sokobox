#include "theme.hpp"
#include <algorithm>
#include <cmath>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace theme {
Tint::Tint(HSV target, HSV reference)
    : shift((target.hue - reference.hue) / 360.f),
      saturation(float(target.saturation) / reference.saturation),
      value(float(target.value) / reference.value) {}

ImVec4 Tint::apply(ImVec4 color) const {
    if (shift == 0 && saturation == 1 && value == 1)
        return color;
    float h, s, v;
    ImGui::ColorConvertRGBtoHSV(color.x, color.y, color.z, h, s, v);
    h += shift;
    ImGui::ColorConvertHSVtoRGB(h - std::floor(h), std::min(1.f, s * saturation),
                              std::min(1.f, v * value), color.x, color.y, color.z);
    return color;
}

ImU32 Tint::operator()(int r, int g, int b, int a) const {
    return ImGui::ColorConvertFloat4ToU32(apply(ImColor(r, g, b, a)));
}

Color Tint::world(Color base) const {
    ImU32 c = (*this)(base.r, base.g, base.b, base.a);
    return {static_cast<unsigned char>(c >> IM_COL32_R_SHIFT),
            static_cast<unsigned char>(c >> IM_COL32_G_SHIFT),
            static_cast<unsigned char>(c >> IM_COL32_B_SHIFT), base.a};
}

static Palette active(Settings{});
const Palette& skin = active;

void apply(const Settings& settings) {
    active = Palette(settings);
#ifdef __EMSCRIPTEN__
    EM_ASM({ Module.palette($0, $1, $2, $3, $4); },
           skin.ink, skin.panel, skin.button, skin.gold, skin.cream);
#endif
    auto& style = ImGui::GetStyle();
    ImGui::StyleColorsDark(&style);
    for (auto& color : style.Colors)
        color = skin.base.apply(color);
    style.Colors[ImGuiCol_Text] = ImColor(skin.cream);
    style.Colors[ImGuiCol_Button] = ImColor(skin.button);
    style.Colors[ImGuiCol_ButtonHovered] = ImColor(skin.hover);
    style.Colors[ImGuiCol_SliderGrab] = ImColor(skin.ink);
    style.Colors[ImGuiCol_SliderGrabActive] = ImColor(skin.cream);
}
} // namespace theme
