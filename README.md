# Sokobox - A sokoban/xye inspired puzzle game.

**A puzzle game where you push boxes to reach objects or unlock doors, to eventually complete a level.**

<img src="20260628_sample.png"/>

**NOTE:** Also check `20260628_sample.mp4` for a brief demo clip.

## Quick Start

To get started with building from source, you can download this repository and install `libzstd-dev` on your system, then run `build.sh`.

Choose **New Game** to browse the levelsets. The included **First Steps** set contains an untimed puzzle and a two-minute puzzle. Options control camera following and the FPS display for this session. Use the mouse or arrow keys and Enter to navigate.

## Theme

**Options** has independent **Base hue** and **Contrast hue** sliders. Each Reset restores that slider’s original hue. Changes are saved to the running game's `sokobox.ini`. When using `build.sh`, edit `build/sokobox.ini` after the first build. The script uses `static/sokobox.ini` for new installations and keeps existing settings.

In `[Settings.Theme]`, use `BASE_HUE`, `BASE_SATURATION`, and `BASE_VALUE` for backgrounds, floors and dark buttons. Use `CONTRAST_HUE`, `CONTRAST_SATURATION`, and `CONTRAST_VALUE` for text and primary buttons. Hue is an integer from 0 to 359 degrees. Saturation and value are integer percentages from 0 to 100. The two button colors serve as references for the lighter and darker shades in each group. Missing or invalid fields use their original defaults. Restart after editing the file.

## Game Rules

Push each crate onto a shadow of the same color. Matching all shadows of a color lowers its gates. Moving a crate off a shadow raises them again when clear. Fill every shadow to finish. Collectible goals are reserved for later.

The player can move along the xy plane provided by the isometric view using the `WASD` keys, run with `LSHIFT`, or push a crate by walking into it. Press `H` for a hint, `R` to restart, or `Escape` to return to the menu.

It is also possible to zoom the camera in and out with the scroll wheel, move the camera by moving the mouse while holding `LMB`, or reset it with `RMB`.

## Level Editor

Choose **Level Editor** from the main menu. The two previews share the same board. **Iso** shows the game perspective and **2D** separates the tiles for precise editing.

| Control | Action |
| --- | --- |
| Left click or drag | Paint the selected block |
| Right click or drag | Clear the whole cell, including the base and any player start |
| Shift + left click or drag | Add the selected tile on top, up to seven layers including the base |
| Shift + right click or drag | Remove the top layer and keep the base |
| Mouse wheel / middle drag | Zoom at the pointer / pan |
| Fit | Reset the preview |
| Ctrl+Z / Ctrl+Y | Undo / redo a stroke or resize on the current board |
| Ctrl+S | Save the whole set |
| Test / Escape | Play a copy of the current level / return to editing |

The player starts in the center. Select **Player start** and click to move it. Paint a crate on a shadow to start with the crate in place. Shift-right-click the crate to reveal the shadow. Scroll the block palette for more walls.

In either view, point at the base cell to edit a stack. The counter shows its depth. In **2D**, a number marks cells with multiple layers. For multipart sprites, select **Gap** at the bottom of the palette and Shift-click to reserve one empty tier between pieces. Gaps count toward the seven-layer limit. Player starts stay separate. Shadows and open gates accept a single crate at floor level.

Use **+** beside the level selector to add a board. **Settings** edits the set name, author, descriptions, level name, hint, board dimensions, time limit and availability. Apply changes before saving. Shrinking a board crops the right and bottom edges. Undo history resets when changing levels.

**Open** loads all the levels in a box set. Bundled and imported sets open as copies. **Save** creates a folder such as `levels/custom_1/` in the running installation. Reopening an editor-created set updates that folder. Each board needs a player start. Boards without shadows are saved disabled. Add a shadow and enable them in Settings to play them from **New Game**.

Menu keeps the workspace in memory until exit. Save before quitting. When running from `build/`, back up your `build/levels/custom_*/` folders before cleaning the build directory.

## Game Renderer

The game is made using Raylib, which is provided to this project as a prebuilt static library (`lib/raylib/lib/libraylib.a`) along with its public headers (`lib/raylib/include`), so no submodule or system Raylib installation is required. The isometric view uses a cached OpenGL tile buffer, and various sprite atlases are loaded to provide the world elements and transitions.

This simple engine allows up to 7 stacked tiles per tile area including animations, but not allowing walkable transparent tile stacking. The only playable height level is the lowest one at this time.

## Levelsets and Level Handling

See `static/levels/README.md`.

The levelset descriptor is handled using the INI parser and generator library `inipp`.

Serialization is handled via the `cereal` and `bxzstr` libraries, for serializing the main world data structures and compress its stream using Zstandard respectively. A checksum is also added to the level data to avoid possible corruption before compression, if necessary.

**NOTE:** Make sure to install `libzstd-dev` or your distro's `zstd` provider to build from source. (Raylib itself is linked statically from `lib/raylib` and needs no system install.)

## UI and tests

The game uses the Dear ImGui core and OpenGL 3 renderer and C++ string input helpers in `src/extern/imgui`. Raylib provides window and input events. No separate ImGui installation is needed. The menu uses the game atlas, a pixel title and built-in ImGui text.

Run `tests/run_push_test.sh` with an X display or `xvfb-run -a tests/run_push_test.sh` for the starter puzzles, level loading, editor round trips, collision and rendering checks.

## Ongoing Work

+ Add collectible objectives
+ Add main levelset (porting standard microban levels and xye microban levels)
+ Isometric view rotation
+ Sound effects and BGM