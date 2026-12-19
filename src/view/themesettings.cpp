#include "theme.hpp"
#include "util.hpp"
#include <inipp/inipp.h>
#include <fstream>

namespace theme {
Settings load() {
    Settings settings;
    std::ifstream input(SETTINGS_FILE);
    inipp::Ini<char> ini;
    ini.parse(input);
    const auto& section = ini.sections["Settings.Theme"];
    auto read = [&](const std::string& key, int& component, int max) {
        int n;
        if (inipp::get_value(section, key, n) && n >= 0 && n <= max)
            component = n;
    };
    auto read_color = [&](const std::string& name, HSV& color) {
        read(name + "_HUE", color.hue, 359);
        read(name + "_SATURATION", color.saturation, 100);
        read(name + "_VALUE", color.value, 100);
    };
    read_color("BASE", settings.base);
    read_color("CONTRAST", settings.contrast);
    return settings;
}

bool save_hues(const Settings& settings) {
    return util::save_settings("Settings.Theme",
                               {{"BASE_HUE", std::to_string(settings.base.hue)},
                                {"CONTRAST_HUE", std::to_string(settings.contrast.hue)}},
                               {{"BASE_SATURATION", std::to_string(settings.base.saturation)},
                                {"BASE_VALUE", std::to_string(settings.base.value)},
                                {"CONTRAST_SATURATION", std::to_string(settings.contrast.saturation)},
                                {"CONTRAST_VALUE", std::to_string(settings.contrast.value)}});
}
} // namespace theme
