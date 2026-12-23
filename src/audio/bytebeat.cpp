#include "bytebeat.hpp"
#include <quickjs.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace audio {
namespace {
using Clock = std::chrono::steady_clock;
constexpr auto budget = std::chrono::milliseconds(Bytebeat::budgetMs);
constexpr size_t stackLimit = 512 * 1024;

// Compile once without executing the imported expression. The sample function
// has its own global scope and cannot capture the driver's buffer or loop counter.
constexpr char driver[] = R"js(
((source, rate, capacity) => {
    "use strict";
    for (const name of Object.getOwnPropertyNames(Math))
        globalThis[name] = Math[name];
    globalThis.rate = rate;
    const sample = Function("t", "return (\n" + source + "\n);");
    const output = new Float64Array(capacity);
    const buffer = output.buffer;
    let fresh = true;
    return (start, count) => {
        // Many songs create their globals at t=0. Seed them after a seek or live edit.
        if (fresh && start !== 0) sample(0);
        fresh = false;
        for (let i = 0; i < count; ++i) {
            const value = sample(start + i);
            if (typeof value !== "number" && typeof value !== "boolean")
                throw "Expected a numeric sample";
            output[i] = value;
        }
        return buffer;
    };
})
)js";

float normalize(double value, Mode mode) {
    if (!std::isfinite(value))
        return 0;
    if (mode == Mode::Float)
        return float(std::clamp(value, -1.0, 1.0));
    int byte = int(std::fmod(std::floor(value), 256.0)) & 255;
    if (mode == Mode::Signed)
        byte ^= 128;
    return (byte - 128) / 128.f;
}
} // namespace

// The interrupt handler retains this address for the lifetime of the runtime.
struct Bytebeat::Runtime {
    JSRuntime* vm = JS_NewRuntime();
    JSContext* ctx = nullptr;
    JSValue render = JS_UNDEFINED;
    Clock::time_point deadline;
    float blockMs = 0;

    ~Runtime() {
        if (ctx) {
            JS_FreeValue(ctx, render);
            JS_FreeContext(ctx);
        }
        if (vm)
            JS_FreeRuntime(vm);
    }

    static int interrupt(JSContext*, void* opaque) {
        return Clock::now() >= static_cast<Runtime*>(opaque)->deadline;
    }

    [[noreturn]] void fail() {
        JSValue error = JS_GetException(ctx);
        std::string message = "Track execution failed";
        if (Clock::now() >= deadline) {
            message = "Track exceeded the " + std::to_string(budget.count()) + " ms execution budget";
        } else if (JS_IsString(error) || JS_IsError(error)) {
            const char* text = JS_ToCString(ctx, error);
            if (text) {
                message.assign(text, std::min<size_t>(std::strlen(text), 160));
                JS_FreeCString(ctx, text);
            }
        }
        JS_FreeValue(ctx, error);
        throw std::invalid_argument(message);
    }

    void compile(const Track& track) {
        if (!vm)
            throw std::invalid_argument("Cannot create track runtime");
        JS_SetMemoryLimit(vm, memoryLimit);
        JS_SetMaxStackSize(vm, stackLimit);
        JS_SetCanBlock(vm, false);
        JS_SetInterruptHandler(vm, interrupt, this);
        deadline = Clock::now() + budget;
        ctx = JS_NewContext(vm);
        if (!ctx)
            throw std::invalid_argument("Cannot create track context");
        JSValue factory = JS_Eval(ctx, driver, sizeof(driver) - 1, "bytebeat.js", JS_EVAL_TYPE_GLOBAL);
        if (JS_IsException(factory))
            fail();
        JSValue args[] = {JS_NewStringLen(ctx, track.source.data(), track.source.size()),
                          JS_NewInt32(ctx, track.rate), JS_NewInt32(ctx, blockSize)};
        if (!JS_IsException(args[0]))
            render = JS_Call(ctx, factory, JS_UNDEFINED, 3, args);
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, factory);
        if (JS_IsException(render) || JS_IsUndefined(render))
            fail();
    }

    void fill(uint64_t start, float* samples, size_t count, Mode mode) {
        const auto begin = Clock::now();
        deadline = begin + budget;
        JSValue args[] = {JS_NewFloat64(ctx, double(start)), JS_NewInt32(ctx, int(count))};
        JSValue result = JS_Call(ctx, render, JS_UNDEFINED, 2, args);
        blockMs = std::chrono::duration<float, std::milli>(Clock::now() - begin).count();
        if (JS_IsException(result))
            fail();
        size_t bytes = 0;
        auto* data = JS_GetArrayBuffer(ctx, &bytes, result);
        if (!data || bytes != blockSize * sizeof(double)) {
            JS_FreeValue(ctx, result);
            throw std::invalid_argument("Invalid sample buffer");
        }
        for (size_t i = 0; i < count; ++i) {
            double value;
            std::memcpy(&value, data + i * sizeof(double), sizeof(value));
            samples[i] = normalize(value, mode);
        }
        JS_FreeValue(ctx, result);
    }
};

Bytebeat::Bytebeat(const Track& track, uint64_t start) : mode(track.mode), cursor(start) {
    if (track.rate < 1 || track.rate > maxRate)
        throw std::invalid_argument("Sample rate must be 1 to 48000 Hz.");
    if (track.source.empty() || track.source.size() > 16384)
        throw std::invalid_argument("Enter an expression of up to 16 KiB.");
    runtime = std::make_unique<Runtime>();
    runtime->compile(track);
}

Bytebeat::~Bytebeat() = default;

void Bytebeat::render(float* samples, size_t count) {
    while (count) {
        size_t n = std::min(count, blockSize);
        runtime->fill(cursor, samples, n, mode);
        cursor += n;
        samples += n;
        count -= n;
    }
}

float Bytebeat::block_ms() const {
    return runtime->blockMs;
}

size_t Bytebeat::memory_used() const {
    JSMemoryUsage usage{};
    JS_ComputeMemoryUsage(runtime->vm, &usage);
    return size_t(usage.malloc_size);
}
} // namespace audio
