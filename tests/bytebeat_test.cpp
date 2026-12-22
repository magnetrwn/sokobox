#include "../src/audio/bytebeat.hpp"
#include <cassert>
#include <stdexcept>

int main() {
    using namespace audio;
    Expression notes("notes=[0,3,7,10], note=notes[(t>>12)&3], note==7 ? pow(2,3) : note", 8000);
    assert(notes.evaluate(4096) == 3 && notes.evaluate(8192) == 8);
    assert(Expression("(-1 >>> 1) + (-3 >> 1)", 8000).evaluate(0) == 2147483645);
    Track track;
    track.source = "t";
    Bytebeat wave(track);
    float samples[4];
    wave.seek(254);
    wave.render(samples, 2);
    wave.render(samples + 2, 2);
    assert(wave.position() == 258 && samples[1] == 127/128.f && samples[2] == -1);
    track.mode = Mode::Signed;
    Bytebeat signedWave(track);
    signedWave.seek(127);
    signedWave.render(samples, 2);
    assert(samples[0] == 127/128.f && samples[1] == -1);
    track.mode = Mode::Float;
    track.source = "2*sin(2*PI*t/rate)";
    Bytebeat tone(track);
    tone.seek(2000);
    tone.render(samples, 1);
    assert(samples[0] == 1);
    try {
        Expression bad("t + (", 8000);
        assert(false);
    } catch (const std::invalid_argument&) {}
}
