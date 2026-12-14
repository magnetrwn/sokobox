#include "theme.hpp"

namespace theme {
static Palette active(defaultHue);
const Palette& skin = active;

void apply(int hue) {
    active = Palette(hue);
    auto& style = ImGui::GetStyle();
    ImGui::StyleColorsDark(&style);
    for (auto& color : style.Colors)
        color = skin.rotate(color);
    style.Colors[ImGuiCol_Text] = ImColor(skin.cream);
    style.Colors[ImGuiCol_Button] = ImColor(skin.button);
    style.Colors[ImGuiCol_ButtonHovered] = ImColor(skin.hover);
    style.Colors[ImGuiCol_SliderGrab] = ImColor(skin.ink);
    style.Colors[ImGuiCol_SliderGrabActive] = ImColor(skin.cream);
}
} // namespace theme
