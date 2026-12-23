#pragma once
#include "synthworker.hpp"
#include <raylib.h>
#include <utility>

namespace audio {
// The game thread owns raylib streams and consumes only completed blocks.
class TrackPlayer {
    SynthWorker& worker;
    SynthWorker::Channel channel;
    AudioStream stream{};
    bool enabled = true;
    bool requested = false, started = false, paused = false;
    SynthWorker::Block block{};
    SynthWorker::Status status;

  public:
    TrackPlayer(SynthWorker& worker, SynthWorker::Channel channel) : worker(worker), channel(channel) {}
    TrackPlayer(const TrackPlayer&) = delete;
    TrackPlayer& operator=(const TrackPlayer&) = delete;
    ~TrackPlayer();
    bool is_enabled() const { return enabled; }
    void set_enabled(bool value);
    bool play(const Track& track, uint64_t start = 0);
    float block_ms() const { return status.blockMs; }
    size_t memory_used() const { return status.used; }
    const std::string& error() const { return status.error; }
    void update();
    void stop();
    void pause(bool value);
    void volume(int percent);
    bool active() const { return requested; }
    bool playing() const { return active() && !paused; }
    uint64_t position() const { return block.start; }
    const auto& waveform() const { return block.samples; }
    void validate(std::map<int, Track> tracks) { worker.validate(std::move(tracks)); }
    auto validation() { return worker.validation(); }
};

// The preview has its own stream so it never rewinds the background synth.
class AudioManager {
    struct Device {
        Device();
        ~Device();
    } device;
    SynthWorker worker;
    TrackPlayer background{worker, SynthWorker::Background};
    std::optional<Track> current;
    std::optional<int> menuSelection;
    void select(const Track* track);

  public:
    TrackPlayer preview{worker, SynthWorker::Preview};
    void set_enabled(bool enabled);
    void menu(int global);
    void level(const Track* track);
    void update(bool suspendBackground);
};
} // namespace audio
