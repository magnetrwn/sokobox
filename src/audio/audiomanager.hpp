#pragma once
#include "synthworker.hpp"
#include <raylib.h>
#include <utility>

namespace audio {
// Native builds stream through raylib. The browser owns its Web Audio queue.
inline constexpr unsigned backgroundFadeMs = 125, shortFadeMs = 15;

class TrackPlayer {
    enum class State { Idle, Live, Fading, Suspended };
    State state = State::Idle;
    struct Pending {
        Track track;
        uint64_t start = 0;
    };
    std::optional<Pending> pending;
    int percent = 0;
    bool start_stream(const Track& track, uint64_t start);
    void halt();
    void suspend(bool value);
    void set_gain(int value);
    void fade_out();
    bool quiet() const;
    void pump();
    friend class AudioManager;
    bool audible() const { return state == State::Live || state == State::Fading; }
#ifdef __EMSCRIPTEN__
    int buffered = 0;
#else
    SynthWorker& worker;
    AudioStream stream{};
    bool started = false;
#endif
    SynthWorker::Channel channel;
    bool enabled = true;
    bool requested = false, paused = false;
    SynthWorker::Block block{};
    SynthWorker::Status status;

  public:
#ifdef __EMSCRIPTEN__
    explicit TrackPlayer(SynthWorker::Channel channel) : channel(channel) {}
    int queued_blocks() const { return buffered; }
    void validate(const std::map<int, Track>& tracks);
    std::optional<SynthWorker::Validation> validation();
#else
    TrackPlayer(SynthWorker& worker, SynthWorker::Channel channel) : worker(worker), channel(channel) {}
    void validate(std::map<int, Track> tracks) { worker.validate(std::move(tracks)); }
    auto validation() { return worker.validation(); }
#endif
    TrackPlayer(const TrackPlayer&) = delete;
    TrackPlayer& operator=(const TrackPlayer&) = delete;
    ~TrackPlayer();
    bool is_enabled() const { return enabled; }
    void set_enabled(bool value);
    bool play(const Track& track, uint64_t start = 0);
    float block_ms() const { return status.blockMs; }
    size_t memory_used() const { return status.used; }
    const std::string& error() const { return status.error; }
    void update(bool wait = false);
    void stop();
    void pause(bool value);
    void volume(int percent);
    bool active() const { return requested; }
    bool playing() const { return active() && !paused; }
    uint64_t position() const { return pending ? pending->start : block.start; }
    const auto& waveform() const { return block.samples; }
};

// The preview has its own stream so it never rewinds the background synth.
class AudioManager {
#ifdef __EMSCRIPTEN__
    TrackPlayer background{SynthWorker::Background};
#else
    struct Device {
        Device();
        ~Device();
    } device;
    SynthWorker worker;
    TrackPlayer background{worker, SynthWorker::Background};
#endif
    std::optional<Track> current;
    std::optional<int> menuSelection;
    void select(const Track* track);

  public:
#ifdef __EMSCRIPTEN__
    TrackPlayer preview{SynthWorker::Preview};
#else
    TrackPlayer preview{worker, SynthWorker::Preview};
#endif
    void set_enabled(bool enabled);
    void menu(int global);
    void level(const Track* track);
    void update(bool suspendBackground);
};
} // namespace audio
