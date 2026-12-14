# Sokobox - A sokoban/xye inspired puzzle game.

**A puzzle game where you push boxes to reach objects or unlock doors, to eventually complete a level.**

<img src="20261214_menu.png"/>
<img src="20261214_game.png"/>
<img src="20261214_editor.png"/>

## Quick Start

Extract the ZIP for your platform into a writable folder and run `sokobox` or `sokobox.exe`. Keep `sokobox.ini`, `res/` and `levels/` beside the executable. Back up your edited levelsets and settings before replacing an installation.

## Building on Linux amd64

Use CMake 3.22 or newer and a C++17 compiler. On Ubuntu, install the following packages for both targets.

```sh
sudo apt-get install build-essential cmake ninja-build rsync zip unzip libx11-dev g++-mingw-w64-x86-64
```

| Command | Result |
| --- | --- |
| `./build.sh` | Build and launch locally with settings and saves in `build/` |
| `./build.sh linux` | Create `dist/sokobox-amd64-linux.zip` |
| `./build.sh windows` | Cross-compile with MinGW-w64 and create `dist/sokobox-amd64-windows.zip` |
| `./build.sh all` | Create both archives |

Each target uses its own build directory. Packaging copies the defaults from `static/`, so local saves in `build/` stay private. Linux binaries depend on the build host's glibc and C++ runtime versions. Build on the oldest distribution you intend to support.

Run `./tests/check_dist.sh` after building both archives. Run `./tests/run_push_test.sh` with a display, or use `xvfb-run -a ./tests/run_push_test.sh` with Xvfb, xauth and Mesa installed.

## Releases

Push a tag such as `v1.0.0` to trigger **Release Sokobox**. For a manual run, open **Actions → Release Sokobox → Run workflow** and enter an existing tag in the `tag` field. Both paths build the tagged checkout, so the tag must include the packaging scripts.

The workflow runs `./build.sh all`, checks both ZIPs, and runs the Linux gameplay tests under Xvfb. After those checks pass, a separate publishing job creates a GitHub release with generated notes and attaches both archives. Running it again for an existing release replaces the two matching ZIPs and preserves its notes. The workflow uses the repository's built-in token and needs permission to write release assets.

## Game Rules

Each level of this game has a set goal of either collecting all the objects required, or placing all boxes in the correct shadow area spots on the map.

The player can move along the xy plane provided by the isometric view using the `WASD` keys, run with `LSHIFT`, or move boxes and pick up objects by running into them, if not blocked.

It is also possible to zoom the camera in and out with the scroll wheel, move the camera by moving the mouse while holding `LMB`, or reset it with `RMB`.

## Game Renderer

The game is made using Raylib, which is bundled as a static library with its headers in `extern/lib/`. The isometric view is rendered in software, and various sprite atlases are loaded to provide the world elements and transitions.

This simple engine allows up to 7 stacked tiles per tile area including animations, but not allowing walkable transparent tile stacking. The only playable height level is the lowest one at this time.

Raylib and Zstandard are linked from `extern/lib/linux/` or `extern/lib/windows/` using shared headers in `extern/lib/include/`. Normal builds are offline. Maintainers can regenerate both Zstandard archives with `./extern/build-zstd.sh`, which downloads and verifies the pinned upstream source using curl and sha256sum.

## Levelsets and Level Handling

See `static/levels/README.md`.

The levelset descriptor is handled using the INI parser and generator library `inipp`.

Serialization is handled via the `cereal` and `bxzstr` libraries, for serializing the main world data structures and compress its stream using Zstandard respectively. A checksum is also added to the level data to avoid possible corruption before compression, if necessary.
