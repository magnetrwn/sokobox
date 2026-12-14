#pragma once
#include <imgui.h>
#include <raylib.h>
#include <cmath>

namespace theme {
constexpr int defaultHue = 228;

// Rotate from the authored colors each time, so changing hue never accumulates
// rounding error. Keep the relative hues of highlights, shadows and accents.
struct Palette {
    int hue;
    ImVec4 rotate(ImVec4 color) const {
        if (hue == defaultHue)
            return color;
        float h, s, v;
        ImGui::ColorConvertRGBtoHSV(color.x, color.y, color.z, h, s, v);
        h += (hue - defaultHue) / 360.f;
        ImGui::ColorConvertHSVtoRGB(h - std::floor(h), s, v, color.x, color.y, color.z);
        return color;
    }

    ImU32 color(int r, int g, int b, int a = 255) const {
        return ImGui::ColorConvertFloat4ToU32(rotate(ImColor(r, g, b, a)));
    }

    Color world(Color base) const {
        ImU32 c = color(base.r, base.g, base.b, base.a);
        return {static_cast<unsigned char>(c >> IM_COL32_R_SHIFT),
                static_cast<unsigned char>(c >> IM_COL32_G_SHIFT),
                static_cast<unsigned char>(c >> IM_COL32_B_SHIFT), base.a};
    }

    explicit Palette(int degrees) : hue(degrees) {}
    ImU32 ink = color(13, 17, 37), navy = color(19, 25, 48), panel = color(33, 40, 73);
    ImU32 gold = color(255, 201, 97), cream = color(255, 243, 210);
    ImU32 mint = color(108, 235, 194), muted = color(174, 190, 224);
    ImU32 button = color(55, 69, 117), hover = color(81, 104, 161);
    ImU32 bevel = color(91, 109, 160), shadow = color(39, 53, 96);
    ImU32 primaryShadow = color(178, 93, 55), titleShadow = color(185, 88, 49);
    ImU32 dusk = color(44, 55, 97), star = color(85, 104, 156), diamond = color(105, 121, 177, 42);
    ImU32 overlay = color(12, 16, 36, 165);
    ImU32 selected = color(255, 236, 190), brush = color(60, 73, 114), canvas = color(43, 54, 88);
    ImU32 darkCell = color(62, 78, 119), lightCell = color(69, 86, 129), line = color(40, 52, 84);
    ImU32 cursor = color(255, 220, 150, 46);
    Color darkFloor = world({55, 65, 99, 255}), lightFloor = world({62, 72, 107, 255});
    Color background = world({58, 68, 102, 255});
};

extern const Palette& skin;
void apply(int hue);
} // namespace theme
