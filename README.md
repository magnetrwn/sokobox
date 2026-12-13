# Sokobox - A sokoban/xye inspired puzzle game.

**A puzzle game where you push boxes to reach objects or unlock doors, to eventually complete a level.**

<img src="20260628_sample.png"/>

**NOTE:** Also check `20260628_sample.mp4` for a brief demo clip.

## Quick Start

To get started with building from source, you can download this repository and install `libzstd-dev` on your system, then run `build.sh`.

Choose **New Game** to browse the levelsets. The included **First Steps** set contains an untimed puzzle and a two-minute puzzle. Options control camera following and the FPS display for this session. Use the mouse or arrow keys and Enter to navigate.

## Game Rules

Push each crate onto a shadow of the same color. Matching all shadows of a color lowers its gates. Moving a crate off a shadow raises them again when clear. Fill every shadow to finish. Collectible goals are reserved for later.

The player can move along the xy plane provided by the isometric view using the `WASD` keys, run with `LSHIFT`, or push a crate by walking into it. Press `H` for a hint, `R` to restart, or `Escape` to return to the menu.

It is also possible to zoom the camera in and out with the scroll wheel, move the camera by moving the mouse while holding `LMB`, or reset it with `RMB`.

## Game Renderer

The game is made using Raylib, which is provided to this project as a prebuilt static library (`lib/raylib/lib/libraylib.a`) along with its public headers (`lib/raylib/include`), so no submodule or system Raylib installation is required. The isometric view uses a cached OpenGL tile buffer, and various sprite atlases are loaded to provide the world elements and transitions.

This simple engine allows up to 7 stacked tiles per tile area including animations, but not allowing walkable transparent tile stacking. The only playable height level is the lowest one at this time.

## Levelsets and Level Handling

See `static/levels/README.md`.

The levelset descriptor is handled using the INI parser and generator library `inipp`.

Serialization is handled via the `cereal` and `bxzstr` libraries, for serializing the main world data structures and compress its stream using Zstandard respectively. A checksum is also added to the level data to avoid possible corruption before compression, if necessary.

**NOTE:** Make sure to install `libzstd-dev` or your distro's `zstd` provider to build from source. (Raylib itself is linked statically from `lib/raylib` and needs no system install.)

## UI and tests

The game uses the Dear ImGui core and OpenGL 3 renderer in `src/extern/imgui`. Raylib provides window and input events. No separate ImGui installation is needed. The menu uses the game atlas, a pixel title and built-in ImGui text.

Run `tests/run_push_test.sh` with an X display or `xvfb-run -a tests/run_push_test.sh` for the starter puzzles, level loading, collision and rendering checks.

## Ongoing Work

+ Add collectible objectives
+ Add level editor
+ Add main levelset (porting standard microban levels and xye microban levels)
+ Isometric view rotation
+ Sound effects and BGM