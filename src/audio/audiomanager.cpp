#include "audiomanager.hpp"
#include "levelset.hpp"
#include <algorithm>
#ifndef __EMSCRIPTEN__
#include "streamoutput.hpp"
#endif

namespace audio {
#ifndef __EMSCRIPTEN__
namespace {
// Raylib callbacks have no user-data parameter. Each of the game's two
// streams has its own output queue and callback.
StreamOutput outputs[2];
template<SynthWorker::Channel channel>
void render(void* data, unsigned frames) {
    constexpr auto duration = channel == SynthWorker::Background ? backgroundFadeMs : shortFadeMs;
    outputs[channel].render(static_cast<float*>(data), frames, duration, shortFadeMs);
}
} // namespace

TrackPlayer::~TrackPlayer() {
    halt();
    if (IsAudioStreamValid(stream))
        UnloadAudioStream(stream);
}

bool TrackPlayer::start_stream(const Track& track, uint64_t start) {
    if (!IsAudioStreamValid(stream) && IsAudioDeviceReady()) {
        stream = LoadAudioStream(maxRate, 32, 1);
        if (IsAudioStreamValid(stream))
            SetAudioStreamCallback(stream, channel == SynthWorker::Background ?
                                   render<SynthWorker::Background> : render<SynthWorker::Preview>);
    }
    if (!IsAudioStreamValid(stream))
        return false;
    outputs[channel].reset();
    set_gain(percent);
    worker.start(channel, track, start);
    return true;
}

void TrackPlayer::pump() {
    status = worker.status(channel);
    auto& output = outputs[channel];
    bool submitted = false;
    while (!output.full() && worker.pop(channel, block, !started && !submitted)) {
        output.push(block.samples);
        submitted = true;
    }
    if (!started && submitted) {
        PlayAudioStream(stream);
        started = true;
    }
}

void TrackPlayer::halt() {
    if (started)
        StopAudioStream(stream);
    started = false;
    worker.stop(channel);
}

void TrackPlayer::suspend(bool value) {
    worker.pause(channel, value);
    if (!started)
        return;
    if (value)
        PauseAudioStream(stream);
    else
        ResumeAudioStream(stream);
}

void TrackPlayer::set_gain(int value) { outputs[channel].volume(value); }
void TrackPlayer::fade_out() { outputs[channel].fade(); }
bool TrackPlayer::quiet() const { return !started || outputs[channel].quiet(); }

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

bool TrackPlayer::play(const Track& track, uint64_t start) {
    if (!enabled)
        return false;
    if (auto message = track.validation_error()) {
        status.error = message;
        return false;
    }
    pending = Pending{track, start};
    percent = std::clamp(track.volume, 0, 100);
    requested = true;
    paused = false;
    status = {};
    block.start = start;
    return true;
}

void TrackPlayer::stop() {
    pending.reset();
    requested = paused = false;
    status = {};
    block = {};
}

void TrackPlayer::pause(bool value) {
    if (requested)
        paused = value;
}

void TrackPlayer::volume(int value) {
    if (percent == value)
        return;
    percent = std::clamp(value, 0, 100);
    if (state == State::Live && !pending && playing())
        set_gain(percent);
}

void TrackPlayer::update(bool wait) {
    // The requested transport state changes immediately for the UI. Keep
    // feeding the outgoing stream until the audio clock confirms silence.
    const bool hold = wait || !playing();
    const bool retire = !requested || pending.has_value();
    if (state == State::Live && (hold || retire)) {
        fade_out();
        state = State::Fading;
    }

    if (!hold && !retire && (state == State::Suspended || state == State::Fading)) {
        // A quick resume can reverse an unfinished fade at its current gain.
        set_gain(percent);
        if (state == State::Suspended)
            suspend(false);
        state = State::Live;
    } else if (state == State::Fading && quiet()) {
        if (!retire)
            suspend(true);
        state = State::Suspended;
    }

    if (state == State::Suspended && retire) {
        halt();
        state = State::Idle;
        status = {};
        block = {};
    }

    if (state == State::Idle && pending && !hold) {
        block.start = pending->start;
        if (!start_stream(pending->track, pending->start)) {
            stop();
            status.error = "Audio device unavailable.";
            return;
        }
        pending.reset();
        state = State::Live;
    }

    if (!audible())
        return;
    pump();
    if (!status.error.empty()) {
        TraceLog(LOG_WARNING, "Stopping music: %s", status.error.c_str());
        halt();
        state = State::Idle;
        requested = pending.has_value();
        if (pending)
            status = {};
    }
}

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
    background.pause(suspendBackground || preview.audible());
    background.update();
    preview.update(background.audible());
}
} // namespace audio
