#ifndef UTIL_HPP_
#define UTIL_HPP_

#include <cstddef>
#include <string>
#include <map>
#include <fstream>
#include <algorithm>
#include <stdexcept>
#include <unistd.h>
#include <raylib.h>
#include <inipp/inipp.h>

#include "typedef.hpp"

class util {
public:
    //static std::string abs_dir();
    static std::string cfg_string(const std::string& section, const std::string& key,
                                  const std::string& fallback = {});
    using ConfigValues = std::map<std::string, std::string>;
    static bool save_settings(const std::string& section, ConfigValues pending,
                              const ConfigValues& defaults = {});
    static usize cfg_usize(const std::string& section, const std::string& key);
    static f32 cfg_f32(const std::string& section, const std::string& key);
    static bool cfg_bool(const std::string& section, const std::string& key);

    static f32 clamp_lh(f32& value, const f32 lowLimit, const f32 highLimit) {
        f32 original = value;
        value = std::max(lowLimit, std::min(value, highLimit));
        return original - value;
    }

    static f32 clamp_l(f32& value, const f32 lowLimit) {
        f32 original = value;
        value = std::max(value, lowLimit);
        return original - value;
    }

    static f32 clamp_h(f32& value, const f32 highLimit) {
        f32 original = value;
        value = std::min(value, highLimit);
        return original - value;
    }

    static f32 randf() {
        return static_cast<f32>(GetRandomValue(0, RAND_MAX)) / static_cast<f32>(RAND_MAX);
    }

    static int randi(const int low, const int high) {
        return GetRandomValue(low, high);
    }

};

#endif