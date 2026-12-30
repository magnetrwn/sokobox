#pragma once
#include <imgui.h>
#include <raylib.h>

namespace theme {
struct Fonts {
    ImFont* regular;
    ImFont* condensed;
    ImFont* mono;
};
extern const Fonts& fonts;
void load_fonts();
void load_clean_fonts();

struct HSV {
    int hue, saturation, value;
};

// Reference colors for the dark button and the gold primary button.
// Hue is in degrees, saturation and value are percentages.
constexpr HSV referenceBase = {228, 55, 46};
constexpr HSV referenceContrast = {40, 62, 100};

struct Settings {
    HSV base = {270, 55, 46};
    HSV contrast = {257, 62, 100};
};

Settings load();
bool save_hues(const Settings& settings);

// Always derive shades from the original artwork, never the previous frame.
class Tint {
    float shift, saturation, value;

  public:
    Tint(HSV target, HSV reference);
    ImVec4 apply(ImVec4 color) const;
    ImU32 operator()(int r, int g, int b, int a = 255) const;
    Color world(Color color) const;
};

struct Palette {
    Settings settings;
    Tint base, contrast;
    explicit Palette(Settings colors)
        : settings(colors), base(colors.base, referenceBase), contrast(colors.contrast, referenceContrast) {}

    ImU32 ink = base(13, 17, 37), navy = base(19, 25, 48), panel = base(33, 40, 73);
    ImU32 button = base(55, 69, 117), hover = base(81, 104, 161);
    ImU32 bevel = base(91, 109, 160), shadow = base(39, 53, 96);
    ImU32 dusk = base(44, 55, 97), star = base(85, 104, 156), diamond = base(105, 121, 177, 42);
    ImU32 brightStar = base(174, 190, 224), overlay = base(12, 16, 36, 165);
    ImU32 brush = base(60, 73, 114), canvas = base(43, 54, 88);
    ImU32 darkCell = base(62, 78, 119), lightCell = base(69, 86, 129), line = base(40, 52, 84);
    Color darkFloor = base.world({55, 65, 99, 255}), lightFloor = base.world({62, 72, 107, 255});
    Color background = base.world({58, 68, 102, 255});

    ImU32 gold = contrast(255, 201, 97), cream = contrast(255, 243, 210);
    // Lighten toward white so the stripe stays distinct even at full value.
    ImU32 hoverHighlight = ImColor::HSV(settings.contrast.hue / 360.f,
                                        0.65f * (settings.contrast.saturation / 100.f),
                                        0.35f + 0.65f * (settings.contrast.value / 100.f));
    ImU32 mint = contrast(108, 235, 194), muted = contrast(174, 190, 224);
    ImU32 primaryShadow = contrast(178, 93, 55), titleShadow = contrast(185, 88, 49);
    ImU32 selected = contrast(255, 236, 190), cursor = contrast(255, 220, 150, 46);
};

extern const Palette& skin;
void apply(const Settings& settings);
} // namespace theme
