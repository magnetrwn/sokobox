// One Web Audio clock per channel lets the Sequencer suspend the background
// with its already scheduled samples intact.
class MusicChannel {
    queue = [];
    paused = false;
    error = '';

    play(track, volume) {
        this.stop();
        try {
            if (!this.context) {
                this.context = new AudioContext();
                this.gain = this.context.createGain();
                this.gain.connect(this.context.destination);
            }
            this.volume(volume);
            this.synth = createSynth(track, block => this.enqueue(block, track.size), message => this.fail(message));
            this.pending = true;
            this.resume();
        } catch (error) {
            this.fail(String(error));
        }
    }

    resume() {
        if (this.synth && !this.paused)
            this.context.resume().catch(() => this.fail('Could not resume browser audio'));
    }

    volume(percent) {
        if (this.gain) this.gain.gain.value = Math.max(0, Math.min(1, percent / 100));
    }

    pause(value) {
        this.paused = value;
        if (value) this.context?.suspend();
        else this.resume();
    }

    stop() {
        if (this.synth) {
            this.synth.close();
            this.context.suspend();
        }
        this.synth = null;
        for (const block of this.queue) {
            if (!block.node) continue;
            block.node.onended = null;
            block.node.stop();
        }
        this.queue = [];
        this.paused = this.pending = false;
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
