// Only this fixed driver is embedded in the sandbox. Song text arrives as data
// over a private port, never as part of the frame markup or a page script.
function bytebeatWorker() {
    'use strict';
    function compile(source) {
        return Function('t', 'return (\n' + source + '\n);');
    }

    function renderer({source, rate, mode, start, size, budget}) {
        for (const name of Object.getOwnPropertyNames(Math)) self[name] = Math[name];
        self.rate = rate;
        const sample = compile(source);
        const now = performance.now.bind(performance);
        let cursor = start, phase = 48000, held = 0, fresh = true;

        function normalize(value) {
            if (typeof value !== 'number' && typeof value !== 'boolean')
                throw Error('Expected a numeric sample');
            value = +value;
            if (!Number.isFinite(value)) return 0;
            if (mode === 2) return Math.max(-1, Math.min(1, value));
            const byte = Math.floor(value) & 255;
            return ((mode === 1 ? byte ^ 128 : byte) - 128) / 128;
        }

        return () => {
            const samples = new Float32Array(size);
            const begin = now(), start = cursor;
            if (fresh && cursor !== 0) sample(0);
            fresh = false;
            for (let i = 0; i < size; ++i) {
                if (phase >= 48000) {
                    held = normalize(sample(cursor++));
                    phase -= 48000;
                }
                samples[i] = held;
                phase += rate;
            }
            const ms = now() - begin;
            if (ms > budget) throw Error('Track exceeded the ' + budget + ' ms execution budget');
            return {samples, start, ms};
        };
    }

    self.onmessage = ({ports: [port]}) => {
        self.onmessage = null;
        const reply = port.postMessage.bind(port);
        let render;
        port.onmessage = ({data}) => {
            let id = -1;
            try {
                if (data?.checks) {
                    // Checking a draft must never execute it.
                    for (const track of data.checks) {
                        id = track.id;
                        if (track.error) throw Error(track.error);
                        compile(track.source);
                    }
                    reply({id, error: ''});
                    return;
                }
                if (data) render = renderer(data);
                const block = render();
                reply(block, [block.samples.buffer]);
            } catch (error) {
                reply({id, error: String(error).slice(0, 160) || 'Track execution failed'});
            }
        };
        reply({ready: true});
    };
}

// A sandboxed frame without allow-same-origin gives its blob worker an opaque
// origin. The frame owns termination even when a sample never returns.
function hostSynth() {
    let worker;
    onpagehide = () => worker?.terminate();
    onmessage = event => {
        if (event.source !== parent) return;
        const url = URL.createObjectURL(new Blob([event.data], {type: 'text/javascript'}));
        worker = new Worker(url);
        worker.postMessage(null, event.ports);
        URL.revokeObjectURL(url);
    };
}

function createSynth(request, receive, fail) {
    const frame = document.createElement('iframe');
    frame.hidden = true;
    frame.sandbox = 'allow-scripts';
    frame.srcdoc = `<meta http-equiv="Content-Security-Policy"
        content="default-src 'none'; script-src 'unsafe-inline' 'unsafe-eval'; worker-src blob:">
        <script>(${hostSynth})()</script>`;
    const {port1, port2} = new MessageChannel();
    frame.onload = () => frame.contentWindow.postMessage('(' + bytebeatWorker + ')()', '*', [port2]);
    document.body.append(frame);

    // Keep scheduling overhead outside the 50 ms render measurement. A second,
    // independent timeout catches non-returning JS, which cannot poll a deadline.
    let timer = setTimeout(() => fail('Could not start the audio worker'), 5000);
    function send(data = null) {
        timer = setTimeout(() => fail('Track worker timed out'), 1000);
        port1.postMessage(data);
    }
    port1.onmessage = ({data}) => {
        clearTimeout(timer);
        if (data.ready) send(request);
        else receive(data);
    };
    return {
        next: () => send(),
        close() {
            clearTimeout(timer);
            port1.close();
            frame.onload = null;
            frame.remove();
        }
    };
}
