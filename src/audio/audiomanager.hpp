#pragma once
#include "bytebeat.hpp"
#include <raylib.h>
#include <array>
#include <optional>

namespace audio {
class TrackPlayer {
    AudioStream stream{};
    std::optional<Bytebeat> synth;
    bool paused = false;
    int rate = 0, phase = 0;
    float sample = 0;
    uint64_t start = 0;
    std::array<float, Bytebeat::blockSize> buffer{}, source{};
    std::string failure;
    size_t used = 0;
    double nextMeasurement = 0;
    void fill();

  public:
    TrackPlayer() = default;
    TrackPlayer(const TrackPlayer&) = delete;
    TrackPlayer& operator=(const TrackPlayer&) = delete;
    ~TrackPlayer();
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

// The preview has its own stream so it never rewinds the background synth.
class AudioManager {
    struct Device {
        Device();
        ~Device();
    } device;
    TrackPlayer background;
    std::optional<Track> current;
    std::optional<int> menuSelection;
    void select(const Track* track);

  public:
    TrackPlayer preview;
    void menu(int global);
    void level(const Track* track);
    void update(bool suspendBackground);
};
} // namespace audio
