#include "audiomanager.hpp"
#include "levelset.hpp"
#include <algorithm>

namespace audio {
#ifndef __EMSCRIPTEN__
TrackPlayer::~TrackPlayer() {
    stop();
    if (IsAudioStreamValid(stream))
        UnloadAudioStream(stream);
}

bool TrackPlayer::play(const Track& track, uint64_t start) {
    if (!enabled)
        return false;
    if (!IsAudioStreamValid(stream) && IsAudioDeviceReady())
        stream = LoadAudioStream(maxRate, 32, 1);
    if (!IsAudioStreamValid(stream))
        return false;
    stop();
    worker.start(channel, track, start);
    requested = true;
    block.start = start;
    volume(track.volume);
    return true;
}

void TrackPlayer::update() {
    if (!active())
        return;
    auto latest = worker.status(channel);
    if (!latest.error.empty()) {
        stop();
        TraceLog(LOG_WARNING, "Stopping music: %s", latest.error.c_str());
    }
    status = std::move(latest);
    if (!playing())
        return;

    // Prime raylib's double buffer only after the worker has a block in reserve.
    bool submitted = false;
    for (int i = 0; i < 2 && IsAudioStreamProcessed(stream); ++i) {
        if (!worker.pop(channel, block, !started && !submitted))
            break;
        UpdateAudioStream(stream, block.samples.data(), int(block.samples.size()));
        submitted = true;
    }
    if (!started && submitted) {
        PlayAudioStream(stream);
        started = true;
    }
}

void TrackPlayer::stop() {
    if (started)
        StopAudioStream(stream);
    if (requested)
        worker.stop(channel);
    requested = started = paused = false;
    status = {};
    block = {};
}

void TrackPlayer::pause(bool value) {
    if (!active() || value == paused)
        return;
    paused = value;
    worker.pause(channel, paused);
    if (!started)
        return;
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

#endif

void TrackPlayer::set_enabled(bool value) {
    enabled = value;
    if (!enabled)
        stop();
}

void AudioManager::set_enabled(bool enabled) {
    if (background.is_enabled() == enabled)
        return;
    background.set_enabled(enabled);
    preview.set_enabled(enabled);
    menuSelection.reset();
}

void AudioManager::select(const Track* track) {
    if (!track) {
        background.stop();
        current.reset();
        return;
    }
    if (!background.is_enabled())
        return;
    // The library may be rescanned between scenes. Compare the sound itself,
    // since IDs are local to each set and pointers may have expired.
    if (background.active() && current && current->source == track->source &&
        current->mode == track->mode && current->rate == track->rate) {
        background.volume(track->volume);
        return;
    }
    if (background.play(*track))
        current = *track;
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
