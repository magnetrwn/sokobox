#include "audiomanager.hpp"
#include <algorithm>
#include <utility>

namespace audio {
AudioManager::~AudioManager() {
    stop();
    if (IsAudioStreamValid(stream))
        UnloadAudioStream(stream);
    if (initialized && IsAudioDeviceReady())
        CloseAudioDevice();
}

bool AudioManager::play(Bytebeat beat, const Track& track, uint64_t t) {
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
    synth->seek(t);
    phase = maxRate;
    volume(track.volume);
    update();
    PlayAudioStream(stream);
    return true;
}

void AudioManager::fill() {
    // Hold each source sample until the next track tick. A fixed output rate
    // keeps buffer latency independent of the selected Bytebeat rate.
    start = synth->position();
    for (auto& out : buffer) {
        if (phase >= maxRate) {
            synth->render(&sample, 1);
            phase -= maxRate;
        }
        out = sample;
        phase += rate;
    }
    UpdateAudioStream(stream, buffer.data(), int(buffer.size()));
}

void AudioManager::update() {
    // Raylib streams are double buffered. Bound the work even after a stall.
    for (int i = 0; i < 2 && playing() && IsAudioStreamProcessed(stream); ++i)
        fill();
}

void AudioManager::stop() {
    if (active())
        StopAudioStream(stream);
    synth.reset();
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
