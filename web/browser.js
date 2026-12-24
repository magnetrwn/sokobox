'use strict';

const byId = id => document.getElementById(id);
const canvas = byId('canvas');
const frame = byId('screen');
const dialog = byId('sets');
const storage = byId('storage');
const notice = byId('notice');
const userRoot = '/sokobox';
let persistent = false;
let syncing = false;
let pending = false;
let replayMode = false;
const replayRoot = userRoot + '/replays';

// Keep the game's GLFW keyboard listeners out of the native transfer dialog.
for (const type of ['keydown', 'keypress', 'keyup']) {
    window.addEventListener(type, event => {
        if (dialog.open) event.stopImmediatePropagation();
        else if (event.ctrlKey && ['KeyS', 'KeyA', 'KeyD'].includes(event.code)) event.preventDefault();
        // Cancel Firefox Quick Find on keypress. Cancelling keydown would
        // also suppress the character event that GLFW passes to ImGui.
        else if (type === 'keypress' && Module.editingText && !event.ctrlKey && !event.metaKey &&
                 !event.altKey && (event.key === '/' || event.key === "'")) event.preventDefault();
    }, true);
}
// A real paste event provides clipboard text synchronously for ImGui's Ctrl+V.
window.addEventListener('paste', event => {
    if (dialog.open || !Module.editingText) return;
    Module.pastedText = event.clipboardData.getData('text/plain');
    event.preventDefault();
});
canvas.oncontextmenu = event => event.preventDefault();
// Leave Ctrl+wheel to the browser. GLFW consumes ordinary wheel events for game zoom.
canvas.addEventListener('wheel', event => {
    if (event.ctrlKey) event.stopImmediatePropagation();
}, { capture: true, passive: true });
byId('fullscreen').onclick = () => document.documentElement.requestFullscreen();
byId('back').onclick = () => dialog.close();
dialog.onclose = () => canvas.focus();
byId('import').onclick = () => byId('file').click();

// Keep packaged /levels separate from the user's IndexedDB mount. Block main
// until the initial read completes, so startup never overwrites existing saves.
function restore() {
    const fs = Module.FS;
    fs.mkdir(userRoot);
    fs.mkdir('/import');
    Module.addRunDependency('load-saves');
    function restored(error) {
        persistent = !error;
        if (error) {
            console.warn('Sokobox storage unavailable', error);
            if (fs.isMountpoint(fs.lookupPath(userRoot, {follow_mount: false}).node))
                fs.unmount(userRoot);
        }
        fs.mkdirTree(userRoot + '/levels');
        fs.mkdirTree(replayRoot);
        storage.textContent = persistent ? 'Saves are stored in this browser' :
            'Temporary session • Download your files before closing';
        Module.removeRunDependency('load-saves');
    }
    try {
        fs.mount(Module.IDBFS, {}, userRoot);
        fs.syncfs(true, restored);
    } catch (error) {
        restored(error);
    }
}

// Multiple saves can overlap the asynchronous IndexedDB transaction.
function persist() {
    if (!persistent) return;
    if (syncing) { pending = true; return; }
    syncing = true;
    storage.textContent = 'Saving…';
    Module.FS.syncfs(false, error => {
        syncing = false;
        storage.textContent = error ? 'Save failed • Download a backup before closing' : 'Saved in this browser';
        if (pending) { pending = false; persist(); }
    });
}

function downloadSet(dir, name, ini) {
    const files = {'levelset.ini': Module.FS.readFile(dir + '/levelset.ini')};
    for (const match of ini.matchAll(/^LEVEL_DATA[ \t]*=[ \t]*(.+)$/gm)) {
        const board = match[1].trim();
        files[board] = Module.FS.readFile(dir + '/' + board);
    }
    const zip = fflate.zipSync(files, {level: 0}); // Board files already use Zstandard.
    downloadFile((name.replace(/[^\w-]+/g, '-') || 'levelset') + '.zip', zip, 'application/zip');
}

function downloadFile(name, bytes, type) {
    const link = document.createElement('a');
    link.download = name;
    link.href = URL.createObjectURL(new Blob([bytes], {type}));
    link.click();
    setTimeout(() => URL.revokeObjectURL(link.href), 30000);
}

function listSets() {
    const list = byId('library');
    list.replaceChildren();
    for (const root of [userRoot + '/levels', '/levels']) {
        for (const folder of Module.FS.readdir(root).sort()) {
            if (folder.startsWith('.')) continue;
            const dir = root + '/' + folder;
            if (!Module.FS.analyzePath(dir + '/levelset.ini').exists) continue;
            const ini = Module.FS.readFile(dir + '/levelset.ini', {encoding: 'utf8'});
            const name = ini.match(/^LEVELSET_NAME[ \t]*=(.+)$/m)?.[1].trim() || folder;
            const row = document.createElement('li');
            const title = document.createElement('span');
            title.textContent = name;
            const source = document.createElement('small');
            source.textContent = root === '/levels' ? 'Included' : 'Browser • ' + folder;
            title.append(source);
            const download = document.createElement('button');
            download.textContent = 'Export ZIP';
            download.onclick = () => downloadSet(dir, name, ini);
            row.append(title, download);
            list.append(row);
        }
    }
}

function listReplays() {
    const list = byId('library');
    list.replaceChildren();
    for (const name of Module.FS.readdir(replayRoot).sort().reverse()) {
        if (!name.endsWith('.sbr')) continue;
        const row = document.createElement('li');
        const title = document.createElement('span');
        title.textContent = name;
        const download = document.createElement('button');
        download.textContent = 'Export SBR';
        download.onclick = () => downloadFile(name, Module.FS.readFile(replayRoot + '/' + name),
                                               'application/octet-stream');
        row.append(title, download);
        list.append(row);
    }
    if (!list.children.length) list.textContent = 'No saved replays yet.';
}

function showTransfers(replays) {
    replayMode = replays;
    byId('showSets').setAttribute('aria-pressed', String(!replays));
    byId('showReplays').setAttribute('aria-pressed', String(replays));
    byId('file').accept = replays ? '.sbr' : '.zip,application/zip';
    byId('import').textContent = replays ? 'Import SBR' : 'Import ZIP';
    byId('instructions').textContent = replays ?
        'Watch saved runs under New Game → Replays. You also need the matching levelset.' :
        'Save in the editor first. Download a ZIP to back up your work or move it to another device.';
    notice.textContent = replays ? 'Import one Sokobox replay (.sbr).' :
        'Import a ZIP containing one levelset.ini and its .bin files.';
    if (replays) listReplays();
    else listSets();
}
byId('showSets').onclick = () => showTransfers(false);
byId('showReplays').onclick = () => showTransfers(true);

byId('file').onchange = async event => {
    const file = event.target.files[0];
    if (!file) return;
    event.target.value = '';
    const fs = Module.FS;
    byId('import').disabled = byId('showSets').disabled = byId('showReplays').disabled = true;
    try {
        if (replayMode) {
            if (file.size > 4 * 1024 * 1024) throw Error('Replay exceeds 4 MiB.');
            fs.writeFile('/import/replay.sbr', new Uint8Array(await file.arrayBuffer()));
            const error = Module._import_replay();
            if (error) throw Error(Module.UTF8ToString(error));
            listReplays();
            notice.textContent = 'Imported a copy. Choose New Game → Replays to watch.';
            return;
        }
        if (file.size > 16 * 1024 * 1024) throw Error('ZIP exceeds 16 MiB.');
        let bytes = 0, count = 0;
        const entries = fflate.unzipSync(new Uint8Array(await file.arrayBuffer()), {
            filter(entry) {
                if (!/(^|\/)(levelset\.ini|[^/]+\.bin)$/.test(entry.name)) return false;
                if (entry.name.endsWith('levelset.ini') && entry.originalSize > 1024 * 1024)
                    throw Error('Levelset descriptor exceeds 1 MiB.');
                bytes += entry.originalSize;
                if (++count > 2049 || bytes > 32 * 1024 * 1024)
                    throw Error('Too many files or too much data.');
                return true;
            }
        });
        const descriptors = Object.keys(entries).filter(path => /(^|\/)levelset\.ini$/.test(path));
        if (descriptors.length !== 1) throw Error('Choose a ZIP containing exactly one levelset.ini.');
        const prefix = descriptors[0].slice(0, -'levelset.ini'.length);
        for (const [path, data] of Object.entries(entries)) {
            if (!path.startsWith(prefix)) continue;
            const name = path.slice(prefix.length);
            // Never use an archive path as a destination. Ignore editor markers.
            if (!/^(levelset\.ini|[^/\\\0]+\.bin)$/.test(name)) continue;
            fs.writeFile('/import/' + name, data);
        }
        const error = Module._import_levelset();
        if (error) throw Error(Module.UTF8ToString(error));
        listSets();
        notice.textContent = 'Imported a new copy. Open it in Level Editor or choose New Game.';
    } catch (error) {
        notice.textContent = 'Import failed. ' + error.message;
    } finally {
        byId('import').disabled = byId('showSets').disabled = byId('showReplays').disabled = false;
        for (const name of fs.readdir('/import'))
            if (name !== '.' && name !== '..') fs.unlink('/import/' + name);
    }
};

var Module = {
    // Snap once in device pixels. Rounding CSS pixels first makes Firefox resample
    // the whole canvas at fractional page zoom, even on a 1280-wide display.
    fitCanvas(width, height) {
        const dpr = window.devicePixelRatio;
        const available = Math.round(frame.getBoundingClientRect().width * dpr);
        const pixels = Math.max(16, Math.min(width * 2, Math.floor(available / 16) * 16));
        const rows = Math.round(height * pixels / width);
        if (canvas.width !== pixels || canvas.height !== rows) {
            canvas.width = pixels;
            canvas.height = rows;
        }
        const cssWidth = pixels / dpr + 'px';
        if (canvas.style.getPropertyValue('--display-width') !== cssWidth)
            canvas.style.setProperty('--display-width', cssWidth);
        return pixels;
    },
    canvas, preRun: [restore], persist,
    palette(ink, panel, button, accent, text) {
        for (const [name, color] of Object.entries({ink, panel, button, accent, text})) {
            const rgb = [color & 255, (color >>> 8) & 255, (color >>> 16) & 255];
            document.documentElement.style.setProperty('--' + name, 'rgb(' + rgb.join(',') + ')');
        }
    },
    ready() {
        // Emscripten GLFW treats fullscreen page zoom as a window resize to the
        // monitor's aspect ratio. fitCanvas owns density, GLFW keeps logical input units.
        if (typeof GLFW !== 'undefined')
            GLFW.devicePixelRatioMQL?.removeEventListener('change', GLFW.onDevicePixelRatioChange);
        byId('loading').hidden = true;
        canvas.focus();
    },
    openTransfers() {
        if (dialog.open) return;
        showTransfers(false);
        dialog.showModal();
    },
    showError(message) {
        byId('loading').textContent = message;
        byId('loading').hidden = false;
    },
    onAbort() { Module.showError('Unable to start Sokobox. Check WebGL 2 support and reload.'); }
};
