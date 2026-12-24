#include "audio/audiomanager.hpp"
#include <emscripten.h>

namespace audio {
TrackPlayer::~TrackPlayer() {
    halt();
}

bool TrackPlayer::start_stream(const Track& track, uint64_t start) {
    const auto fade = channel == SynthWorker::Background ? backgroundFadeMs : shortFadeMs;
    EM_ASM({
        Module.audio.channels[$0].play({
            source: UTF8ToString($1, $2), rate: $3, mode: $4, start: $5, size: $7, budget: $8
        }, $6, $9, $10);
    }, channel, track.source.data(), track.source.size(), track.rate, int(track.mode),
       double(start), percent, int(Bytebeat::blockSize), Bytebeat::budgetMs, fade, shortFadeMs);
    return true;
}

void TrackPlayer::pump() {
    char error[512] = {};
    double position = EM_ASM_DOUBLE({
        const player = Module.audio.channels[$0];
        if (player.error) {
            stringToUTF8(player.error, $1, $2);
            return 0;
        }
        // Only the Sequencer displays samples. Leave BGM entirely in Web Audio.
        if ($0 === 0) return -1;
        HEAP32[$5 >> 2] = player.queue.length;
        const current = player.current();
        if (!current) return -1;
        HEAPF32.set(current.samples, $3 >> 2);
        HEAPF32[$4 >> 2] = current.ms;
        return current.start;
    }, channel, error, int(sizeof(error)), block.samples.data(), &status.blockMs, &buffered);
    if (*error) {
        status.error = error;
    } else if (position >= 0) {
        block.start = uint64_t(position);
    }
}

void TrackPlayer::halt() {
    EM_ASM({ Module.audio.channels[$0].stop(); }, channel);
    buffered = 0;
}

void TrackPlayer::suspend(bool value) {
    EM_ASM({ Module.audio.channels[$0].pause(!!$1); }, channel, value);
}

void TrackPlayer::set_gain(int value) {
    EM_ASM({ Module.audio.channels[$0].volume($1); }, channel, value);
}

void TrackPlayer::fade_out() {
    EM_ASM({ Module.audio.channels[$0].fadeOut(); }, channel);
}

bool TrackPlayer::quiet() const {
    return EM_ASM_INT({ return Module.audio.channels[$0].quiet(); }, channel);
}

void TrackPlayer::validate(const std::map<int, Track>& tracks) {
    EM_ASM({ Module.audio.checks = []; });
    for (const auto& [id, track] : tracks) {
        const auto message = track.validation_error();
        EM_ASM({
            Module.audio.checks.push({id: $0, source: $3 ? "" : UTF8ToString($1, $2),
                                      error: $3 ? UTF8ToString($3) : ""});
        }, id, track.source.data(), track.source.size(), message);
        if (message)
            break;
    }
    EM_ASM({ Module.audio.validate(); });
}

std::optional<SynthWorker::Validation> TrackPlayer::validation() {
    char error[512] = {};
    int id = EM_ASM_INT({
        const result = Module.audio.result;
        if (!result) return -1;
        Module.audio.result = null;
        stringToUTF8(result.error, $0, $1);
        return result.id;
    }, error, int(sizeof(error)));
    if (id < 0)
        return std::nullopt;
    return SynthWorker::Validation{id, error};
}
} // namespace audio
