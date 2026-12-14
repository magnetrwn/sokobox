# Sokobox - A sokoban/xye inspired puzzle game.

**A puzzle game where you push boxes to reach objects or unlock doors, to eventually complete a level.**

<img src="20261214_menu.png"/>
<img src="20261214_game.png"/>
<img src="20261214_editor.png"/>

## Quick Start

Extract the ZIP for your platform into a writable folder and run `sokobox` or `sokobox.exe`. Keep `sokobox.ini`, `res/` and `levels/` beside the executable. Back up your edited levelsets and settings before replacing an installation.

## Building on Linux amd64

Use CMake 3.22 or newer and a C++17 compiler. The following Ubuntu packages supply the build tools. The bundled Windows Raylib archive requires a MinGW-w64 runtime that provides `stat64i32`. Local Windows packages were built with MinGW-w64 GCC 16.2 on Arch Linux.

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

Release ZIPs are tracked in `dist/`. Before tagging, run these commands on a Linux amd64 host with a compatible MinGW-w64 toolchain.

```sh
./build.sh all
./tests/check_dist.sh
./tests/run_push_test.sh
git add dist/
```

Commit both ZIPs with the source they were built from, then push the commit and a new tag such as `v0.1.2`. For a manual release, open **Actions → Release Sokobox → Run workflow** and enter an existing tag that contains both ZIPs.

The workflow checks out the selected tag and publishes its two ZIPs directly. It fails on missing or corrupt archives and warns if the build input fingerprint in a ZIP comment differs from the tagged files. A rerun replaces the matching assets on an existing release and keeps its notes. No compiler is needed on the runner.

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
