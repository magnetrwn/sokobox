#include "synthworker.hpp"
#include <chrono>
#include <utility>

namespace audio {
namespace {
using Clock = std::chrono::steady_clock;
constexpr size_t prebuffer = 3;

// Constructed, used and destroyed exclusively inside SynthWorker::run.
struct Renderer {
    Bytebeat synth;
    int rate;
    int phase = maxRate;
    float sample = 0;
    Clock::time_point nextMeasurement{};

    Renderer(const Track& track, uint64_t start) : synth(track, start), rate(track.rate) {}

    void fill(SynthWorker::Block& block) {
        block.start = synth.position();
        auto& buffer = block.samples;
        if (rate == maxRate) {
            synth.render(buffer.data(), buffer.size());
            return;
        }

        // Hold each source sample until the next track tick. Keep the fractional
        // phase and last sample across boundaries, even for very low rates.
        std::array<float, Bytebeat::blockSize> source;
        const size_t count = (phase + (buffer.size() - 1) * rate) / maxRate;
        synth.render(source.data(), count);
        size_t index = 0;
        for (auto& out : buffer) {
            if (phase >= maxRate) {
                sample = source[index++];
                phase -= maxRate;
            }
            out = sample;
            phase += rate;
        }
    }
};
} // namespace

SynthWorker::SynthWorker() : thread(&SynthWorker::run, this) {}

SynthWorker::~SynthWorker() {
    {
        std::lock_guard lock(mutex);
        quitting = true;
    }
    wake.notify_one();
    thread.join();
}

void SynthWorker::Pipe::reset() {
    ++revision;
    track.reset();
    paused = false;
    head = count = 0;
    status = {};
}

void SynthWorker::start(Channel channel, const Track& track, uint64_t start) {
    std::lock_guard lock(mutex);
    auto& pipe = pipes[channel];
    pipe.reset();
    pipe.track = track;
    pipe.start = start;
    wake.notify_one();
}

void SynthWorker::stop(Channel channel) {
    std::lock_guard lock(mutex);
    pipes[channel].reset();
    wake.notify_one();
}

void SynthWorker::pause(Channel channel, bool paused) {
    std::lock_guard lock(mutex);
    pipes[channel].paused = paused;
    wake.notify_one();
}

SynthWorker::Status SynthWorker::status(Channel channel) {
    std::lock_guard lock(mutex);
    return pipes[channel].status;
}

bool SynthWorker::pop(Channel channel, Block& block, bool starting) {
    std::lock_guard lock(mutex);
    auto& pipe = pipes[channel];
    if (pipe.count < (starting ? prebuffer : 1))
        return false;
    block = pipe.blocks[pipe.head];
    pipe.head = (pipe.head + 1) % pipe.blocks.size();
    --pipe.count;
    wake.notify_one();
    return true;
}

void SynthWorker::validate(std::map<int, Track> tracks) {
    std::lock_guard lock(mutex);
    ++draft;
    checks = std::move(tracks);
    result.reset();
    wake.notify_one();
}

std::optional<SynthWorker::Validation> SynthWorker::validation() {
    std::lock_guard lock(mutex);
    return std::exchange(result, std::nullopt);
}

void SynthWorker::check_one(std::unique_lock<std::mutex>& lock) {
    auto check = checks.extract(checks.begin());
    const auto version = draft;
    lock.unlock();
    Validation answer{check.key(), {}};
    try {
        Bytebeat test(check.mapped());
    } catch (const std::exception& e) {
        answer.error = e.what();
    }
    lock.lock();
    if (version == draft && (checks.empty() || !answer.error.empty())) {
        checks.clear();
        result = std::move(answer);
    }
}

void SynthWorker::run() {
    std::array<std::optional<Renderer>, 2> renderers;
    std::array<uint64_t, 2> revisions{};
    std::unique_lock lock(mutex);
    auto needsWork = [&](Channel channel) {
        const auto& pipe = pipes[channel];
        return revisions[channel] != pipe.revision ||
               (pipe.track && !pipe.paused && pipe.status.error.empty() && pipe.count < pipe.blocks.size());
    };

    for (;;) {
        wake.wait(lock, [&] {
            return quitting || !checks.empty() || needsWork(Preview) || needsWork(Background);
        });
        if (quitting)
            return;

        if (!checks.empty()) {
            check_one(lock);
            continue;
        }

        const Channel channel = needsWork(Preview) ? Preview : Background;
        auto& pipe = pipes[channel];
        auto& renderer = renderers[channel];
        const auto revision = pipe.revision;
        const bool changed = revision != revisions[channel];
        revisions[channel] = revision;
        const auto track = changed ? pipe.track : std::nullopt;
        const auto start = pipe.start;
        const bool render = pipe.track && !pipe.paused;
        auto status = pipe.status;

        // Never hold the queue lock during compilation, synthesis, GC or teardown.
        lock.unlock();
        Block block;
        try {
            if (changed) {
                renderer.reset();
                if (track)
                    renderer.emplace(*track, start);
            }
            if (render) {
                renderer->fill(block);
                status.blockMs = renderer->synth.block_ms();
                if (channel == Preview && Clock::now() >= renderer->nextMeasurement) {
                    status.used = renderer->synth.memory_used();
                    renderer->nextMeasurement = Clock::now() + std::chrono::milliseconds(200);
                }
            }
        } catch (const std::exception& e) {
            status.error = e.what();
            if (renderer) {
                status.blockMs = renderer->synth.block_ms();
                status.used = renderer->synth.memory_used();
            }
            renderer.reset();
        }
        lock.lock();
        // A stop, seek or replacement may have arrived during this block.
        if (pipe.revision == revision) {
            if (render && status.error.empty()) {
                pipe.blocks[(pipe.head + pipe.count) % pipe.blocks.size()] = block;
                ++pipe.count;
            }
            pipe.status = std::move(status);
        }
    }
}
} // namespace audio
