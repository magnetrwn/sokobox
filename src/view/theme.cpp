#include "theme.hpp"
#include "util.hpp"
#include <algorithm>
#include <cmath>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace theme {
static Fonts faces{};
const Fonts& fonts = faces;

static ImFontConfig font_config() {
    ImFontConfig config;
    config.Flags = ImFontFlags_NoLoadError;
    const auto samples = util::cfg_string("Settings.Fonts", "OVERSAMPLE_H", "0");
    if (samples.size() == 1 && samples[0] >= '1' && samples[0] <= '3')
        config.OversampleH = samples[0] - '0';
#ifdef __EMSCRIPTEN__
    // Give small strokes extra coverage on narrow canvases.
    config.RasterizerMultiply = 1.25f;
#endif
    return config;
}

void load_fonts() {
    auto config = font_config();
    config.PixelSnapH = true;
    faces = {};
    faces.mono = ImGui::GetIO().Fonts->AddFontDefaultVector(&config);
}

void load_clean_fonts() {
    auto& io = ImGui::GetIO();
    const auto config = font_config();
    auto load = [&](const char* key, const char* path, ImFont* fallback) {
        const auto file = util::cfg_string("Resources.Fonts", key, path);
        auto* font = io.Fonts->AddFontFromFileTTF(file.c_str(), ImGui::GetStyle().FontSizeBase, &config);
        return font ? font : fallback;
    };
    faces.regular = load("REGULAR", "res/fonts/Roboto-Regular.ttf", faces.mono);
    faces.condensed = load("CONDENSED", "res/fonts/Roboto_Condensed-Regular.ttf", faces.regular);
}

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
