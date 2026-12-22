#include "bytebeat.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace audio {
Bytebeat::Bytebeat(const Track& track) : expression(track.source, track.rate), mode(track.mode) {
    if (track.rate < 1 || track.rate > maxRate)
        throw std::invalid_argument("Sample rate must be 1 to 48000 Hz.");
}

void Bytebeat::render(float* samples, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        double value = expression.evaluate(cursor++);
        if (!std::isfinite(value))
            samples[i] = 0;
        else if (mode == Mode::Float)
            samples[i] = float(std::clamp(value, -1.0, 1.0));
        else {
            int byte = int(std::fmod(std::floor(value), 256.0)) & 255;
            if (mode == Mode::Signed)
                byte ^= 128;
            samples[i] = (byte - 128) / 128.f;
        }
    }
}
} // namespace audio
