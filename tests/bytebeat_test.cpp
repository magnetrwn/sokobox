#include "../src/audio/streamoutput.hpp"
#include "../src/audio/synthworker.hpp"
#include <chrono>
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

template<class Predicate>
static void wait_for(Predicate ready) {
    using namespace std::chrono;
    auto deadline = steady_clock::now() + seconds(3);
    while (!ready()) {
        if (steady_clock::now() >= deadline)
            throw std::runtime_error("Worker timed out");
        std::this_thread::sleep_for(milliseconds(1));
    }
}

static void test_fades() {
    StreamOutput output;
    std::array<float, Bytebeat::blockSize> input;
    input.fill(1);
    auto render = [&](unsigned count) {
        std::array<float, 3000> samples{};
        for (unsigned i = 0; i < count; i += 256) {
            while (!output.full()) output.push(input);
            output.render(samples.data() + i, std::min(256u, count - i), 125, 15);
        }
        return samples[count - 1];
    };

    output.volume(100);
    check(render(3000) == 0.5f);
    check(render(3000) == 1);
    output.fade();
    check(render(3000) == 0.5f && !output.quiet());
    output.volume(100); // Resume halfway through a pause.
    check(render(1) >= 0.5f && render(1) < 0.501f);
    render(2998);
    check(render(3000) == 1);
    output.volume(50);
    check(render(360) == 0.75f && render(360) == 0.5f);
    output.fade();
    check(render(3000) == 0.25f && render(2999) > 0 && !output.quiet());
    check(render(1) == 0 && output.quiet());
    check(render(3000) == 0);
}

static void test_worker() {
    SynthWorker worker;
    constexpr auto bg = SynthWorker::Background;
    constexpr auto preview = SynthWorker::Preview;
    Track track;
    track.rate = 11025;
    track.source = "t";
    worker.start(bg, track, 0);
    SynthWorker::Block block;

    // Cross multiple ring wraps, including a non-integral sample-rate ratio.
    for (size_t i = 0; i < 12; ++i) {
        wait_for([&] { return worker.pop(bg, block, i == 0); });
        for (size_t j = 0; j < block.samples.size(); ++j) {
            size_t t = (i * block.samples.size() + j) * track.rate / maxRate;
            check(block.samples[j] == (int(t & 255) - 128) / 128.f);
        }
    }

    worker.pause(bg, true);
    track.rate = maxRate;
    track.source = "t ? next() : (next = (()=>{let n=0;return ()=>++n%127})(),0)";
    worker.start(preview, track, 0);
    wait_for([&] { return worker.pop(preview, block, true); });
    check(worker.status(preview).used > 0 && worker.status(preview).blockMs > 0);
    check(block.samples[1] == -127/128.f);
    wait_for([&] { return worker.pop(preview, block, false); });
    check(block.start == Bytebeat::blockSize && block.samples[0] == (int(block.start % 127) - 128)/128.f);

    // Replacing a track invalidates queued blocks as well as late results.
    track.source = "0";
    worker.start(preview, track, 2345);
    wait_for([&] { return worker.pop(preview, block, true); });
    check(block.start == 2345 && block.samples[0] == -1);
    worker.stop(preview);
    check(!worker.pop(preview, block, false));
    worker.pause(bg, false);
    wait_for([&] { return worker.pop(bg, block, false); });
    check(block.start == (12 * Bytebeat::blockSize * 11025 + maxRate - 1) / maxRate);

    Track bad;
    bad.source = "t+(";
    worker.validate({{1, track}, {2, bad}});
    std::optional<SynthWorker::Validation> answer;
    wait_for([&] { return (answer = worker.validation()).has_value(); });
    check(answer->id == 2 && !answer->error.empty());
    worker.validate({{2, bad}});
    worker.validate({{3, track}});
    wait_for([&] { return (answer = worker.validation()).has_value(); });
    check(answer->id == 3 && answer->error.empty());

    bad.source = "(()=>{while(true){}})()";
    worker.start(preview, bad, 0);
    wait_for([&] { return !worker.status(preview).error.empty(); });
    check(worker.status(preview).error.find("budget") != std::string::npos);
    check(worker.status(preview).blockMs >= Bytebeat::budgetMs);
    worker.start(preview, track, 0);
    wait_for([&] { return worker.pop(preview, block, true); });
    check(worker.status(preview).error.empty());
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
        test_worker();
        test_fades();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Bytebeat test failed: %s\n", e.what());
        return 1;
    }
}
