// One Web Audio clock per channel lets the Sequencer suspend the background
// with its already scheduled samples intact.
class MusicChannel {
    queue = [];
    paused = false;
    error = '';

    play(track, volume, fadeMs, smoothMs) {
        this.stop();
        try {
            if (!this.context) {
                this.context = new AudioContext();
                this.gain = this.context.createGain();
                this.gain.connect(this.context.destination);
            }
            this.fadeMs = fadeMs;
            this.smoothMs = smoothMs;
            this.gain.gain.cancelScheduledValues(0);
            this.gain.gain.value = 0;
            this.volume(volume);
            this.synth = createSynth(track, block => this.enqueue(block, track.size), message => this.fail(message));
            this.pending = true;
            this.resume();
        } catch (error) {
            this.fail(String(error));
        }
    }

    resume() {
        clearTimeout(this.suspendTimer);
        if (this.synth && !this.paused)
            this.context.resume().catch(() => this.fail('Could not resume browser audio'));
    }

    // Use short linear segments for smoothstep so a new request can
    // interrupt a ramp at its current gain without a discontinuity.
    ramp(to, ms) {
        const gain = this.gain.gain;
        const now = this.context.currentTime;
        const from = gain.value;
        gain.cancelScheduledValues(now);
        gain.setValueAtTime(from, now);
        for (let i = 1; i <= 32; ++i) {
            const t = i / 32;
            gain.linearRampToValueAtTime(from + (to - from) * t * t * (3 - 2 * t), now + t * ms / 1000);
        }
        this.rampEnd = now + ms / 1000;
    }

    volume(percent) {
        this.level = Math.max(0, Math.min(1, percent / 100));
        if (this.started) this.ramp(this.level, this.fading ? this.fadeMs : this.smoothMs);
        this.fading = false;
    }

    fadeOut() {
        this.fading = true;
        if (this.started) this.ramp(0, this.fadeMs);
    }

    quiet() {
        return !this.started || this.context.state !== 'running' || this.context.currentTime >= this.rampEnd;
    }

    suspendAfterDrain() {
        // currentTime is the render clock. Suspending immediately can discard
        // the tail still queued at the device, especially in Firefox.
        clearTimeout(this.suspendTimer);
        const latency = (this.context.baseLatency || 0) + (this.context.outputLatency || 0);
        this.suspendTimer = setTimeout(() => this.context.suspend(), Math.max(50, latency * 1000 + 10));
    }

    pause(value) {
        this.paused = value;
        if (value) this.suspendAfterDrain();
        else this.resume();
    }

    stop() {
        if (this.synth) {
            this.synth.close();
            this.suspendAfterDrain();
        }
        this.synth = null;
        for (const block of this.queue) {
            if (!block.node) continue;
            block.node.onended = null;
            block.node.stop();
        }
        this.queue = [];
        this.started = this.fading = this.paused = this.pending = false;
        this.error = '';
    }

    fail(message) {
        this.stop();
        this.error = message;
    }

    current() {
        return this.queue.find(block => block.end > this.context.currentTime);
    }

    fill() {
        if (this.pending || this.queue.length >= 4) return;
        this.pending = true;
        this.synth.next();
    }

    enqueue(block, size) {
        this.pending = false;
        if (block.error) return this.fail(String(block.error));
        if (!(block.samples instanceof Float32Array) || block.samples.length !== size ||
            !Number.isFinite(block.start) || !Number.isFinite(block.ms))
            return this.fail('Invalid audio block');

        // Prime three blocks, then schedule against the audio clock rather than
        // animation frames. A completed node frees one slot for the worker.
        const ctx = this.context;
        const last = this.queue.at(-1);
        this.queue.push(block);
        if (last?.node || this.queue.length >= 3) {
            // Worker startup can take longer than the fade. Anchor the
            // envelope to the first scheduled samples instead of play().
            if (!this.started) {
                this.started = true;
                if (!this.paused) this.ramp(this.level, this.fadeMs);
            }
            let when = Math.max(last?.end || 0, ctx.currentTime);
            for (const item of this.queue) {
                if (item.node) continue;
                const node = item.node = ctx.createBufferSource();
                // Firefox can take the samples when the buffer is assigned.
                // Populate it first so the source never receives a silent buffer.
                const buffer = ctx.createBuffer(1, size, 48000);
                buffer.copyToChannel(item.samples, 0);
                node.buffer = buffer;
                node.connect(this.gain);
                node.onended = () => {
                    const index = this.queue.indexOf(item);
                    if (index < 0) return;
                    this.queue.splice(index, 1);
                    this.fill();
                };
                node.start(when);
                when += node.buffer.duration;
                item.end = when;
            }
        }
        this.fill();
    }
}

Module.audio = {
    channels: [new MusicChannel(), new MusicChannel()],
    validate() {
        clearTimeout(this.timer);
        this.validator?.close();
        this.validator = null;
        this.result = null;
        const checks = this.checks;
        const done = result => {
            this.validator.close();
            this.validator = null;
            this.result = result;
        };
        // Coalesce consecutive keystrokes before starting a fresh compiler.
        this.timer = setTimeout(() => {
            this.validator = createSynth({checks}, done, error => done({id: checks[0].id, error}));
        }, 100);
    }
};

// Browsers may hold the initial menu context suspended until a gesture.
for (const type of ['pointerdown', 'keydown', 'touchend']) {
    window.addEventListener(type, () => {
        for (const channel of Module.audio.channels) {
            if (channel.context?.state === 'suspended') channel.resume();
        }
    }, true);
}
