#pragma once
#include "bytebeat.hpp"
#include <raylib.h>
#include <array>
#include <optional>

namespace audio {
class AudioManager {
    AudioStream stream{};
    std::optional<Bytebeat> synth;
    bool initialized = false, paused = false;
    int rate = 0, phase = 0;
    float sample = 0;
    uint64_t start = 0;
    std::array<float, Bytebeat::blockSize> buffer{}, source{};
    std::string failure;
    size_t used = 0;
    double nextMeasurement = 0;
    void fill();

  public:
    AudioManager() = default;
    AudioManager(const AudioManager&) = delete;
    AudioManager& operator=(const AudioManager&) = delete;
    ~AudioManager();
    bool play(Bytebeat beat, const Track& track);
    size_t memory_used();
    const std::string& error() const { return failure; }
    void update();
    void stop();
    void pause(bool value);
    void volume(int percent);
    bool active() const { return synth.has_value(); }
    bool playing() const { return active() && !paused; }
    uint64_t position() const { return start; }
    const auto& waveform() const { return buffer; }
};
} // namespace audio
