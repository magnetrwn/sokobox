#include "audiomanager.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace audio {
AudioManager::~AudioManager() {
    stop();
    if (IsAudioStreamValid(stream))
        UnloadAudioStream(stream);
    if (initialized && IsAudioDeviceReady())
        CloseAudioDevice();
}

bool AudioManager::play(Bytebeat beat, const Track& track) {
    if (!initialized) {
        initialized = true;
        InitAudioDevice();
        if (IsAudioDeviceReady()) {
            SetAudioStreamBufferSizeDefault(int(buffer.size()));
            stream = LoadAudioStream(maxRate, 32, 1);
        }
    }
    if (!IsAudioStreamValid(stream))
        return false;
    stop();
    rate = track.rate;
    synth.emplace(std::move(beat));
    nextMeasurement = 0;
    phase = maxRate;
    volume(track.volume);
    update();
    if (active())
        PlayAudioStream(stream);
    return true;
}

void AudioManager::fill() {
    // Hold each source sample until the next track tick. A fixed output rate
    // keeps buffer latency independent of the selected Bytebeat rate.
    start = synth->position();
    if (rate == maxRate) {
        synth->render(buffer.data(), buffer.size());
    } else {
        // Count the ticks through the last output frame before crossing into JS.
        const size_t count = (phase + (buffer.size() - 1) * rate) / maxRate;
        synth->render(source.data(), count);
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
    UpdateAudioStream(stream, buffer.data(), int(buffer.size()));
}

void AudioManager::update() {
    // Raylib streams are double buffered. Bound the work even after a stall.
    try {
        for (int i = 0; i < 2 && playing() && IsAudioStreamProcessed(stream); ++i)
            fill();
    } catch (const std::invalid_argument& e) {
        // Preserve the last reading and diagnostic for the Sequencer.
        const auto last = synth->memory_used();
        stop();
        used = last;
        failure = e.what();
        TraceLog(LOG_WARNING, "Stopping music: %s", failure.c_str());
    }
}

size_t AudioManager::memory_used() {
    // Computing usage walks the heap. Only sample it while the meter is visible.
    if (active() && GetTime() >= nextMeasurement) {
        used = synth->memory_used();
        nextMeasurement = GetTime() + 0.2;
    }
    return used;
}

void AudioManager::stop() {
    if (active())
        StopAudioStream(stream);
    synth.reset();
    failure.clear();
    used = 0;
    paused = false;
    start = 0;
}

void AudioManager::pause(bool value) {
    if (!active() || value == paused)
        return;
    paused = value;
    if (paused)
        PauseAudioStream(stream);
    else
        ResumeAudioStream(stream);
}

void AudioManager::volume(int percent) {
    if (active())
        SetAudioStreamVolume(stream, std::clamp(percent, 0, 100) / 100.f);
}
} // namespace audio
