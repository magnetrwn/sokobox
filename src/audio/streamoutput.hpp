#pragma once
#include "bytebeat.hpp"
#include <algorithm>
#include <array>
#include <atomic>

namespace audio {
// The game thread fills two mono blocks. Raylib consumes them at 48 kHz
// before device resampling. Only the callback touches the envelope and cursor.
class StreamOutput {
    using Samples = std::array<float, Bytebeat::blockSize>;
    std::array<Samples, 2> blocks;
    std::atomic<unsigned> written{0}, read{0};
    size_t cursor = 0;

    // Nonnegative requests are volume percentages. Acknowledge a fade only
    // after its last sample, and only if a newer request hasn't replaced it.
    static constexpr int fadeOut = -1, silent = -2;
    std::atomic<int> request{silent};
    int target = silent;
    unsigned length = 0, elapsed = 0;
    float gain = 0, from = 0, to = 0;

  public:
    // Called only while the stream is stopped.
    void reset() {
        written = read = 0;
        cursor = 0;
        request = target = silent;
        length = elapsed = 0;
        gain = 0;
    }
    bool full() const { return written.load() - read.load() == blocks.size(); }
    void push(const Samples& samples) {
        const unsigned index = written.load();
        blocks[index % blocks.size()] = samples;
        written.store(index + 1);
    }
    void volume(int percent) { request = percent; }
    void fade() { request = fadeOut; }
    bool quiet() const { return request == silent; }

    void render(float* out, unsigned count, unsigned fadeMs, unsigned smoothMs) {
        const int next = request.load();
        if (next != target) {
            const unsigned ms = next < 0 || target < 0 ? fadeMs : smoothMs;
            length = maxRate * ms / 1000;
            elapsed = 0;
            from = gain;
            to = std::max(next, 0) / 100.f;
            target = next;
        }
        unsigned index = read.load();
        const unsigned end = written.load();
        for (unsigned i = 0; i < count; ++i) {
            if (elapsed < length) {
                const float t = float(++elapsed) / length;
                gain = from + (to - from) * t * t * (3 - 2 * t);
            }
            if (target == fadeOut && elapsed == length) {
                int expected = fadeOut;
                request.compare_exchange_strong(expected, silent);
                target = silent;
                gain = 0;
            }
            if (target == silent || index == end) {
                out[i] = 0;
                continue;
            }
            out[i] = gain * blocks[index % blocks.size()][cursor++];
            if (cursor == Bytebeat::blockSize) {
                cursor = 0;
                read.store(++index);
            }
        }
    }
};
} // namespace audio
