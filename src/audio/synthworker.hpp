#pragma once
#include "bytebeat.hpp"
#include <array>
#include <condition_variable>
#include <map>
#include <mutex>
#include <optional>
#include <thread>

namespace audio {
// Only plain track data and finished PCM cross the thread boundary.
class SynthWorker {
  public:
    enum Channel { Background, Preview };
    struct Block {
        std::array<float, Bytebeat::blockSize> samples{};
        uint64_t start = 0;
    };
    struct Status {
        size_t used = 0;
        float blockMs = 0;
        std::string error;
    };
    struct Validation {
        int id = -1;
        std::string error;
    };

    SynthWorker();
    ~SynthWorker();
    void start(Channel channel, const Track& track, uint64_t start);
    void stop(Channel channel);
    void pause(Channel channel, bool paused);
    Status status(Channel channel);
    bool pop(Channel channel, Block& block, bool starting);

    // One Sequencer draft at a time. A new edit replaces outstanding checks.
    void validate(std::map<int, Track> tracks);
    std::optional<Validation> validation();

  private:
    struct Pipe {
        uint64_t revision = 0;
        std::optional<Track> track;
        uint64_t start = 0;
        bool paused = false;
        std::array<Block, 4> blocks;
        size_t head = 0, count = 0;
        void reset();
        Status status;
    };
    std::array<Pipe, 2> pipes;
    std::map<int, Track> checks;
    std::optional<Validation> result;
    uint64_t draft = 0;
    bool quitting = false;
    std::mutex mutex;
    std::condition_variable wake;
    std::thread thread;
    void check_one(std::unique_lock<std::mutex>& lock);
    void run();
};
} // namespace audio
