#include "audiomanager.hpp"
#include "levelset.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace audio {
TrackPlayer::~TrackPlayer() {
    stop();
    if (IsAudioStreamValid(stream))
        UnloadAudioStream(stream);
}

bool TrackPlayer::play(Bytebeat beat, const Track& track) {
    if (!IsAudioStreamValid(stream) && IsAudioDeviceReady())
        stream = LoadAudioStream(maxRate, 32, 1);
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

void TrackPlayer::fill() {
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

void TrackPlayer::update() {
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

size_t TrackPlayer::memory_used() {
    // Computing usage walks the heap. Only sample it while the meter is visible.
    if (active() && GetTime() >= nextMeasurement) {
        used = synth->memory_used();
        nextMeasurement = GetTime() + 0.2;
    }
    return used;
}

void TrackPlayer::stop() {
    if (active())
        StopAudioStream(stream);
    synth.reset();
    failure.clear();
    used = 0;
    paused = false;
    start = 0;
}

void TrackPlayer::pause(bool value) {
    if (!active() || value == paused)
        return;
    paused = value;
    if (paused)
        PauseAudioStream(stream);
    else
        ResumeAudioStream(stream);
}

void TrackPlayer::volume(int percent) {
    if (active())
        SetAudioStreamVolume(stream, std::clamp(percent, 0, 100) / 100.f);
}

AudioManager::Device::Device() {
    InitAudioDevice();
    if (IsAudioDeviceReady())
        SetAudioStreamBufferSizeDefault(int(Bytebeat::blockSize));
}

AudioManager::Device::~Device() {
    if (IsAudioDeviceReady())
        CloseAudioDevice();
}

void AudioManager::select(const Track* track) {
    if (!track || !IsAudioDeviceReady())
        return;
    // The library may be rescanned between scenes. Compare the sound itself,
    // since IDs are local to each set and pointers may have expired.
    if (background.active() && current && current->source == track->source &&
        current->mode == track->mode && current->rate == track->rate) {
        background.volume(track->volume);
        return;
    }
    try {
        if (background.play(Bytebeat(*track), *track))
            current = *track;
    } catch (const std::invalid_argument& e) {
        TraceLog(LOG_WARNING, "Skipping track: %s", e.what());
    }
}

void AudioManager::menu(int global) {
    if (menuSelection != global) {
        menuSelection = global;
        select(LevelSet::default_track(global));
    }
}

void AudioManager::level(const Track* track) {
    menuSelection.reset();
    select(track);
}

void AudioManager::update(bool suspendBackground) {
    background.pause(suspendBackground);
    background.update();
    preview.update();
}
} // namespace audio
