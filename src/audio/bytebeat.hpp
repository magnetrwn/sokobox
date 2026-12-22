#pragma once
#include "expression.hpp"
#include <cstddef>

namespace audio {
enum class Mode { Unsigned, Signed, Float };
inline constexpr int maxRate = 48000;
struct Track {
    std::string name = "New track";
    std::string author, description;
    std::string source = "t * ((t >> 12 | t >> 8) & 63 & t >> 4)";
    Mode mode = Mode::Unsigned;
    int rate = 8000;
    int volume = 20;
};

class Bytebeat {
    Expression expression;
    Mode mode;
    uint64_t cursor = 0;

  public:
    explicit Bytebeat(const Track& track);
    void render(float* samples, size_t count);
    void seek(uint64_t t) {
        expression.reset();
        cursor = t;
    }
    uint64_t position() const { return cursor; }
};
} // namespace audio
