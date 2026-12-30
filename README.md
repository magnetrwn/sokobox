# Sokobox - A sokoban/xye inspired puzzle game.

**A puzzle game where you push boxes to reach objects or unlock doors, to eventually complete a level.**

<video width="640" muted controls type="video/mp4" src="https://github.com/user-attachments/assets/43d7e0aa-7a50-40e5-9720-225d93604251">
</video>

[Full playthrough: Lockpicking](media/v0.2.2/lockpicking-full.mp4)

## Quick Start

Extract the ZIP for your platform into a writable folder and run `sokobox` or `sokobox.exe`. Keep `sokobox.ini`, `res/` and `levels/` beside the executable. Back up your replays, edited levelsets and settings before replacing an installation.

## UI fonts

Sokobox uses ImGui’s built-in monospaced font by default. Turn on **Options → Clean Font** to use Roboto Regular in menus and Roboto Condensed in the HUD and editor. The switch takes effect immediately and saves `CLEAN_FONT` under `[Settings.Fonts]` in `sokobox.ini`.

To customize Clean Font, set `REGULAR` and `CONDENSED` under `[Resources.Fonts]` to paths relative to the game directory, then restart. To use one face throughout, set both paths to the same file. The Sequencer expression stays monospaced. A missing condensed file falls back to the regular face, and a missing regular file falls back to ImGui’s built-in font.

Under `[Settings.Fonts]`, leave `OVERSAMPLE_H = 0` for automatic horizontal oversampling. Values from `1` to `3` set the sampling rate explicitly. Higher values use more font atlas space and can smooth glyph edges without changing text size.

## Replays

Choose **Save Replay** after completing a level to keep that attempt. On desktop, recordings are saved as `.sbr` files in `replays/` beside `levels/` and `res/`. Copy files there to import them. Open **New Game → Replays** to watch a run. Use **Pause** or Space, cycle through 1×, 2×, 4× and 8×, or press R to restart playback.

An action replay records movement, sprint changes, item use and Undo with their original timing. It requires the matching board, starting position, objective and time limit. If sharing a custom puzzle, include the levelset separately. For an editor playtest, save the matching levelset in the editor too. The file format reserves full recordings for future mechanics.

## Playing on the web

Use a browser with WebGL 2 and a keyboard and mouse. The web build runs entirely in the browser. **Save** writes a levelset to IndexedDB on this device. Wait for the footer to say **Saved in this browser** before leaving. Theme changes persist there too. Private browsing, clearing site data or switching browsers can remove or hide your saves. If the footer warns that storage is temporary, export your work before closing the tab.

Click the game or press a key to allow browser audio. Use **Options → Audio** to toggle music or choose the background track. **Level Editor → Sequencer** previews and edits [Bytebeat tracks](static/levels/README.md#music) using the browser's JavaScript engine. Only import levelsets you trust. Browser playback has no per-track memory limit.

Use the wheel over a puzzle to zoom the board. Ctrl+wheel adjusts browser zoom. The canvas fits the available space in whole 16×9 pixel steps, so narrow margins can appear when the display dimensions fall between steps.

The web main menu replaces Exit with **Load/Save**. Choose **Replays** to import or export individual `.sbr` files (up to 4 MiB). Replays are stored in this browser alongside your saved levelsets. Choose **Levelsets** to transfer puzzles as ZIP files.

- **Desktop to web** — ZIP one levelset folder containing `levelset.ini` and the referenced `.bin` files. Choose **Import ZIP**. A new copy appears in **Level Editor → Open** and enabled puzzles appear under **New Game**. The importer accepts a single folder or loose files at the ZIP root. It limits imports to 16 MiB compressed, 32 MiB unpacked and 1,048,576 board cells per set.
- **Web to desktop** — Save in the editor, return to **Load/Save → Levelsets** and choose **Export ZIP**. Extract into a new subdirectory such as `levels/my_set/` beside the desktop executable. The ZIP contains the descriptor and active boards. No account or file upload is involved.

## Building on Linux amd64

Use CMake 3.22 or newer with C11 and C++17 compilers. The following Ubuntu packages supply the desktop build tools. The bundled Windows Raylib archive requires a MinGW-w64 runtime that provides `stat64i32`. Local Windows packages were built with MinGW-w64 GCC 16.2 on Arch Linux.

```sh
sudo apt-get install build-essential cmake cppcheck ninja-build rsync zip unzip libx11-dev g++-mingw-w64-x86-64
```

| Command | Result |
| --- | --- |
| `./build.sh` | Build and launch locally with settings and saves in `build/` |
| `./build.sh debug` | Run Cppcheck on the game sources without compiling or launching the game |
| `./build.sh linux` | Create `dist/sokobox-amd64-linux.zip` |
| `./build.sh windows` | Cross-compile with MinGW-w64 and create `dist/sokobox-amd64-windows.zip` |
| `./build.sh web` | Compile WebAssembly and create `dist/sokobox-web.zip` |
| `./build.sh all` | Run Cppcheck once, then create all three archives |

Only `debug` and `all` require Cppcheck. Both use a native Linux compilation database and cache analysis in `build/cppcheck/`. The checks cover warnings, performance and portability in project code. Diagnostics from bundled dependencies are excluded. Findings are advisory. A missing Cppcheck executable or a failed invocation stops the command.

Each target uses its own build directory. Packaging copies the defaults from `static/`, so local saves in `build/` stay private. Linux binaries depend on the build host's glibc and C++ runtime versions. Build on the oldest distribution you intend to support.

Run `./tests/check_dist.sh` after building all three archives. Run `./tests/run_push_test.sh` with a display, or use `xvfb-run -a ./tests/run_push_test.sh` with Xvfb, xauth and Mesa installed.

Desktop builds compile the bundled [QuickJS-NG engine](extern/quickjs/README.md)
for [Sequencer tracks](static/levels/README.md#music). To run the
audio tests without an audio device, configure a native build and run
`cmake --build build --target bytebeat_test && ./build/bytebeat_test`.

### Web build and GitHub Pages

For `web` and `all`, activate [Emscripten](https://emscripten.org/docs/getting_started/downloads.html) before building. The checked-in wasm32 libraries were built with SDK 4.0.15. To preview locally, serve the extracted ZIP over HTTP.

```sh
source /path/to/emsdk/emsdk_env.sh
./build.sh web
unzip -oq dist/sokobox-web.zip -d build/site
python3 -m http.server 8000 --bind 127.0.0.1 --directory build/site
```

Open [localhost:8000](http://127.0.0.1:8000/). The web build uses relative URLs so it also works under a repository subpath. To rebuild the pinned WebGL 2 Raylib and Zstandard libraries, run `./extern/build-web-libs.sh` with the SDK active. Browser ZIP transfers use the vendored MIT-licensed fflate 0.8.2.

To run the browser synthesis tests, serve the repository root with `python3 -m http.server 8000 --bind 127.0.0.1` and open [tests/web_audio.html](http://127.0.0.1:8000/tests/web_audio.html). The tests exercise sample conversion, timing, validation, isolation and timeout recovery.

In **Settings → Pages → Build and deployment**, select **GitHub Actions** as the source. Push the updated `dist/sokobox-web.zip` to `main`, or run **Actions → Deploy Sokobox to Pages** manually. The workflow publishes only the extracted web archive. User saves stay in each browser.

## Releases

Release ZIPs are tracked in `dist/`. Before tagging, run these commands on a Linux amd64 host with a compatible MinGW-w64 toolchain and the Emscripten SDK active.

The main menu shows the build start time as a Unix timestamp in seconds, for example `Build: 1797685988`. The build script captures it once for all platforms. To include a planned tag, set `SOKOBOX_BUILD_TAG` for the build command only. For example, replace `v0.2.1` below with the tag you plan to create.

```sh
SOKOBOX_BUILD_TAG=v0.2.1 ./build.sh all
./tests/check_dist.sh
./tests/run_push_test.sh
git add dist/
```

Commit all three ZIPs with their source, then create and push the same tag on that commit. The workflow rejects mismatched build timestamps or tags across platforms and checks any embedded tag against the release tag. Plain `./build.sh all` produces timestamp-only builds that can be tagged later. For a manual release, open **Actions → Release Sokobox → Run workflow** and enter an existing tag that contains the release ZIPs.

The workflow checks out the selected tag and publishes its ZIPs directly. It fails on missing or corrupt archives and warns if the build input fingerprint in a ZIP comment differs from the tagged files. A rerun replaces the matching assets on an existing release and keeps its notes. No compiler is needed on the runner.

## Game Rules

Each level of this game has a set goal of either collecting all the objects required, or placing all boxes in the correct shadow area spots on the map.

Choose **WASD** (default) or **WQAS** in **Options**. With WQAS, **Q** and **W** move diagonally up-left and up-right, and **A** and **S** move down-left and down-right. **Steps** defaults to **Free**, which keeps you moving while a key is held. Choose **Single** to move one tile per press. Hold **Shift** to run. Walk into a crate to push it or onto an item to pick it up.

Dark gray **robots** close in on your destination each turn. A robot beside you follows into the tile you leave, while one already guarding an exit stays put. A blocked move costs no turn. Robots can push crates and other robots, but gems and items block them. Even a robot behind a wall will follow you as closely as it can. Try guiding one along a corridor to push a crate onto a shadow. In the editor, choose **Enemies → Robot** to place one on empty ground, a shadow or an open gate.

Picked-up items appear in the top bar. Hold **Ctrl** to highlight the first available item, cycle with **A** or **D**, and release **Ctrl** to use one. To cancel, select the **X** on the left before releasing **Ctrl**. The green Nitro Potion sinks nearby blocks in all eight directions.

Use **Undo** or press `Z` to take back one move or item use and all its effects instantly. You can undo back to the start of the current attempt. The clock keeps running, and undo is unavailable after time runs out.

It is also possible to zoom the camera in and out with the scroll wheel, move the camera by moving the mouse while holding `LMB`, or reset it with `RMB`.

## Editor brushes

Drag with the left button to paint or the right button to clear whole cells. Hold **Shift** to add or remove a single layer. Leaving the grid pauses the stroke until you return.

Hold **Ctrl** when starting a drag in the canvas to fill or clear a rectangle. Release the mouse button to apply the highlighted area, or press **Esc** to cancel. Both corners can be outside the board. Only tiles inside the board change, and **Undo** restores the whole stroke. **Ctrl + Shift** applies layer edits across the rectangle.

## Game Renderer

The game is made using Raylib, which is bundled as a static library with its headers in `extern/lib/`. The isometric view is rendered in software, and various sprite atlases are loaded to provide the world elements and transitions.

This simple engine allows up to 7 stacked tiles per tile area including animations, but not allowing walkable transparent tile stacking. The only playable height level is the lowest one at this time.

Raylib and Zstandard are linked from `extern/lib/linux/`, `extern/lib/windows/` or `extern/lib/web/` using shared headers in `extern/lib/include/`. Normal builds are offline. Maintainers can regenerate the desktop Zstandard archives with `./extern/build-zstd.sh`, which downloads and verifies the pinned upstream source using curl and sha256sum.

## Levelsets and Level Handling

See `static/levels/README.md`.

The levelset descriptor is handled using the INI parser and generator library `inipp`.

Serialization is handled via the `cereal` and `bxzstr` libraries, for serializing the main world data structures and compress its stream using Zstandard respectively. A checksum is also added to the level data to avoid possible corruption before compression, if necessary.
