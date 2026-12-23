#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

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
    struct Runtime;
    std::unique_ptr<Runtime> runtime;
    Mode mode;
    uint64_t cursor;

  public:
    static constexpr int budgetMs = 50;
    static constexpr size_t memoryLimit = 8 * 1024 * 1024;
    static constexpr size_t blockSize = 2048;

    explicit Bytebeat(const Track& track, uint64_t start = 0);
    ~Bytebeat();
    void render(float* samples, size_t count);
    size_t memory_used() const;
    float block_ms() const;
    uint64_t position() const { return cursor; }
};
} // namespace audio
