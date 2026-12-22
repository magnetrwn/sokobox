#include "../src/audio/bytebeat.hpp"
#include <cstdio>
#include <stdexcept>

using namespace audio;

static void check(bool passed) {
    if (!passed)
        throw std::runtime_error("Bytebeat test failed");
}

static void rejected(const std::string& source, const std::string& reason) {
    Track track;
    track.source = source;
    try {
        Bytebeat song(track);
        float sample;
        song.render(&sample, 1);
    } catch (const std::invalid_argument& e) {
        if (std::string(e.what()).find(reason) != std::string::npos)
            return;
        throw;
    }
    throw std::runtime_error("Expected a track error");
}

static void run_tests() {
    Track track;
    track.source = "t";
    float samples[Bytebeat::blockSize + 2];
    Bytebeat wave(track, 254);
    wave.render(samples, 2);
    wave.render(samples + 2, 2);
    check(wave.position() == 258 && samples[1] == 127/128.f && samples[2] == -1);

    track.mode = Mode::Signed;
    Bytebeat signedWave(track, 127);
    signedWave.render(samples, 2);
    check(samples[0] == 127/128.f && samples[1] == -1);

    track.mode = Mode::Float;
    track.source = "2*sin(2*PI*t/rate)";
    Bytebeat tone(track, 2000);
    tone.render(samples, 1);
    check(samples[0] == 1);

    // Keep a closure alive across separate calls and internal block boundaries.
    track.source = R"(t ? next() : (next = (() => {
        let n = 0;
        return function step() { return (++n & 3) / 4; };
    })(), 0))";
    Bytebeat state(track);
    state.render(samples, Bytebeat::blockSize + 2);
    check(samples[0] == 0 && samples[1] == 0.25f && samples[Bytebeat::blockSize + 1] == 0.25f);
    state.render(samples, 1);
    check(samples[0] == 0.5f);

    track.source = R"((t/=48E3)?(P="AB".charCodeAt(t*48E3&1)-64,l+=r+=P,l/10):l=r=0)";
    Bytebeat feedback(track);
    feedback.render(samples, 4);
    check(samples[0] == 0 && samples[1] == 0.2f && samples[2] == 0.5f && samples[3] == 1);

    track.source = "t ? notes.map(x=>x**2).reduce((a,b)=>a+b)/64 : (notes=[0,3,7],0)";
    Bytebeat notes(track, 123);
    notes.render(samples, 1);
    check(samples[0] == 58/64.f);

    track.source = "t ? cache[0] : (cache=new Uint8Array(1024*1024),0)";
    Bytebeat metered(track);
    const auto baseline = metered.memory_used();
    metered.render(samples, 1);
    check(baseline > 0 && metered.memory_used() >= baseline + 1024*1024 &&
          metered.memory_used() < Bytebeat::memoryLimit);

    rejected("t + (", "SyntaxError");
    rejected("() => 0", "numeric sample");
    rejected("(()=>{while(true){}})()", "budget");
    rejected("new Uint8Array(16*1024*1024).length", "memory");
    rejected("(function f(){ return 1 + f(); })()", "stack");
    rejected("missingTrackVariable", "ReferenceError");

    track.source = R"(["next","cache","std","os","require","fetch","process","print"]
                        .every(k => !(k in globalThis)))";
    Bytebeat fresh(track);
    fresh.render(samples, 1);
    check(samples[0] == 1);
}

int main() {
    try {
        run_tests();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Bytebeat test failed: %s\n", e.what());
        return 1;
    }
}
