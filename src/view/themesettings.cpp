#include "theme.hpp"
#include "browser.hpp"
#include <inipp/inipp.h>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <map>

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

// Patch only the two slider values. Regenerating the whole INI would discard
// comments and reorder unrelated settings. Older installs may lack this section.
bool save_hues(const Settings& settings) {
    std::ifstream input(SETTINGS_FILE);
    if (!input)
        return false;
    std::string line, contents;
    bool inTheme = false, found = false;
    const std::string header = "[Settings.Theme]";
    std::map<std::string, int> pending = {{"BASE_HUE", settings.base.hue},
                                          {"CONTRAST_HUE", settings.contrast.hue}};
    auto append_missing = [&] {
        for (const auto& pair : pending)
            contents += pair.first + " = " + std::to_string(pair.second) + "\n";
        pending.clear();
    };
    while (std::getline(input, line)) {
        const auto start = line.find_first_not_of(" \t");
        if (start != std::string::npos && line[start] == '[') {
            if (inTheme)
                append_missing();
            inTheme = line.substr(start, line.find_last_not_of(" \t\r") - start + 1) == header;
            found |= inTheme;
        } else if (inTheme && start != std::string::npos) {
            const auto eq = line.find('=', start);
            const auto key = line.substr(start, line.find_first_of(" \t=", start) - start);
            auto it = pending.find(key);
            if (eq != std::string::npos && it != pending.end()) {
                const auto pos = line.find_first_not_of(" \t", eq + 1);
                const auto begin = pos == std::string::npos ? eq + 1 : pos;
                line.replace(begin, line.find_first_of(" \t\r", begin) - begin, std::to_string(it->second));
                pending.erase(it);
            }
        }
        contents += line + "\n";
    }
    if (input.bad())
        return false;
    input.close();
    if (!found) {
        contents += "\n" + header + "\n";
        pending["BASE_SATURATION"] = settings.base.saturation;
        pending["BASE_VALUE"] = settings.base.value;
        pending["CONTRAST_SATURATION"] = settings.contrast.saturation;
        pending["CONTRAST_VALUE"] = settings.contrast.value;
    }
    append_missing();

    const char* temp = SETTINGS_FILE ".tmp";
    std::ofstream out(temp);
    if (!out)
        return false;
    out << contents;
    out.close();
    std::error_code error;
    if (out)
        std::filesystem::rename(temp, SETTINGS_FILE, error);
    if (out && !error) {
        persist_browser_files();
        return true;
    }
    std::remove(temp);
    return false;
}
} // namespace theme
