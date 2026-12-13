# Sokobox — Performance & Graphics TODO

Backlog of proposed improvements only. **Nothing in this document has been applied yet.**
Each item lists the current behavior (with code references), the problem, a proposed fix, and the expected impact.

Priority legend: **[H]**igh / **[M]**edium / **[L]**ow.

---

## 1. Camera & movement (rendering jitter)

### 1.1 [H] Snap rendered tile positions to the pixel grid

- **Where:** `src/view/isoview.hpp` `draw_tile()` (line ~44) / `to_isometric()`; `src/view/atlas.hpp` `Atlas::draw()`.
- **Current behavior:** Tile screen positions are arbitrary floats. With point (nearest) sampling on small 18–32 px source tiles upscaled 3–5×, every sub-pixel camera movement shifts which source texels map to which destination pixels, so tile edges "pop" pixel-by-pixel as the camera drifts — this is the main source of edge jitter.
- **Proposed fix:** Round the final destination rectangle to integer pixels (or at least to a fixed sub-pixel quantization, e.g. 1/8 px) before `DrawTexturePro`. Because all tiles share the same `position` offset, snapping is globally consistent and tiles never drift relative to each other.
- **Impact:** Eliminates most visible shimmer while the camera eases toward its target; keeps the crisp pixel-art look (no filtering needed).

### 1.2 [H] Camera chases the player's *destination* cell while the player sprite moves in discrete steps

- **Where:** `src/main.cpp` line 176 (`target_camera({player_in.get_x(), player_in.get_y()})`), `src/view/smoothcam.hpp` `step()`, `src/view/world.cpp` `step_transitions()` (player position advances in `STEPS` discrete increments of `INV_STEPS`).
- **Current behavior:** The moment a move starts, the camera target jumps to the next cell and eases there continuously (fractional, every frame), while the player/box sprites advance in 8 discrete steps (`ACTION_STEPS` × `LOOP_TRANSITION_STEP_TRIG`). The relative offset between camera and moving sprite changes every step and every camera ease frame, so the whole scene re-snaps sub-pixel-wise during each move.
- **Proposed fix (pick one or combine):**
  1. Target the camera at the *smooth* position: `player_transition.position` (or the interpolated position) instead of the integer destination, so camera and sprite move in lockstep.
  2. Freeze the camera during an active player transition and re-target only when the move completes.
  3. Quantize camera steps to whole pixels (combine with 1.1) so easing produces discrete 1-px shifts instead of continuous fractions.
- **Impact:** Removes the per-move "scene wobble"; moves look like the classic tile-step of the reference game.

### 1.3 [M] Frame-rate dependent camera integration

- **Where:** `src/view/smoothcam.hpp` `step()`; called from `src/main.cpp` line 179 with `scale = GetFrameTime() / 0.016f`.
- **Current behavior:** `current += diff * clamp_h(dist2, MAX_SPEED) * DIST_SCALE * scale` is a hand-rolled approximation: it clamps the *squared* distance against `MAX_SPEED`, then scales by frame time, so ease speed varies with FPS and with the clamping nonlinearity (fast at mid-range, slow near the target, then a hard stop at `OK_DIST`).
- **Proposed fix:** Use a frame-rate independent exponential ease: `current += diff * (1 - exp(-rate * dt))`, optionally with a small dead-zone. Single tunable `rate`, identical behavior at any FPS/vsync state.
- **Impact:** Consistent, predictable camera feel across refresh rates; easier to tune.

### 1.4 [M] Duplicated pan path on LMB press

- **Where:** `src/main.cpp` lines 172–174.
- **Current behavior:** Left-mouse-press calls **both** `update_pos(GetMouseDelta())` (direct screen-space offset) **and** `update_camera(...)` (world-space offset). `step_camera()` → `center_view_on()` then overwrites `position` from the camera every frame, so the `update_pos` contribution is discarded within the same frame (or fights the recentering on the frame it's applied).
- **Proposed fix:** Remove `update_pos(...)` (keep the world-space camera path), or drop `update_camera` and route panning through `position` only — one source of truth for camera state.
- **Impact:** Removes a click-time position glitch/dead code; makes panning behavior auditable.

### 1.5 [L] Zoom is coarse and unbounded

- **Where:** `src/main.cpp` (mouse wheel handler) / `src/view/isoview.hpp` `update_scale()`.
- **Current behavior:** Each wheel event multiplies *all* atlas scales by `1 + delta*0.1` (10% steps, multiplicative, no clamps).
- **Proposed fix:** Smooth (eased) zoom toward a target scale, clamp min/max, and re-quantize tile scale to the pixel grid (ties into 1.1) so zoomed-in views stay crisp.
- **Impact:** More controlled zoom; avoids huge blur/jitter steps at small scales.

### 1.6 [H] Camera ease floor not scaled by dt (jumps at high FPS)

- **Where:** `src/view/smoothcam.hpp` `step()`; floor passed from `src/view/isoview.hpp` `step_camera()` (`2.0f / (tile_scale * tile_size.x)`, ≈ 2 screen px).
- **Current behavior:** the floor is applied as a per-frame minimum distance (`max_step < floor_dist ? floor_dist`) without multiplying by `dt`. It was tuned as “2 px per frame at 60 FPS”, but at any other frame rate it becomes a minimum *speed* of `floor_dist * FPS` px/s — at 10 000 FPS (no VSYNC) that is 20 000 px/s, so the camera visibly jumps/teleports instead of crawling. Reported by the user in both trees (both share this `SmoothCamera`).
- **Proposed fix:** treat the floor as a reference 60-FPS per-frame distance and convert to a per-frame distance for this frame: `floor_step = floor_dist * 60.0f * dt` — a constant minimum *speed* (120 px/s at the default), identical at any frame rate. No behavior change at 60 FPS.
- **Impact:** frame-rate independent camera ease; the 1-px staircase tail keeps its intended uniform-crawl character at any FPS.

---

## 2. Z-ordering / draw order

### 2.1 [H] Iterate only the visible tile range instead of the whole 60×60 grid

- **Where:** `src/view/world.cpp` `draw()` (line 23: `for (sum = 0; sum < w + h - 1; ...)`), culling currently done per-tile inside `IsometricView::draw_tile()`.
- **Current behavior:** Every frame the painter's-order loop visits **all** `w*h` (up to 3600) cells, copying each `WorldElement` out of the array (see 3.1), and only `draw_tile()` discards off-screen ones. At the default 576×432 window / 100 px tiles only ~100–200 tiles are actually on screen.
- **Proposed fix:** Invert `to_isometric()` to compute the visible `(x, y)` tile-space bounding box from the viewport + camera, then run the existing `sum`/`x` painter's loop only over that box (clamped to level bounds). Keep `draw_tile()`'s cull as a safety net.
- **Impact:** ~95% fewer per-frame tile iterations at default zoom; makes much larger levels (and zoomed-out views) nearly free. This is also the enabling change for raising `LEVEL_W/H` above the current hardcoded 60×60.

### 2.2 [M] Elevated tiles can be overdrawn by same-row tiles (z-order precision)

- **Where:** `src/view/world.cpp` `draw_tile_stack()` (the `up_count` offset), `World::draw()` ordering.
- **Current behavior:** Painter's order is by `x + y` only. A tile stacked upward (e.g. crate-on-shadow, `up_count > 0`) extends *above* its screen cell and can intersect the screen space of same-sum cells drawn later in the loop (e.g. `(x+1, y-1)`), which then overdraw the top of the elevated tile even though they are "behind" it in iso space.
- **Proposed fix:** Two-pass rendering:
  1. Pass 1: ground/walkable layer for all visible cells in `x+y` order.
  2. Pass 2: elevated portions (stacked tiles with `up_count > 0`, player, moving tiles) re-sorted by effective depth `x + y + ε·elevation`, or simply drawn after the full `sum` row of the cell in front of them.
  - Simpler interim fix: give elevated stacks a fractional depth bump (draw a cell with elevation after the next `sum` row).
- **Impact:** Correct occlusion for stacked/vertical assets (tall boxes, crates on shadows, later walls or trees); no visual overdraw glitches at stack boundaries.

### 2.3 [M] Moving tiles sort by their origin cell during transitions

- **Where:** `src/view/world.cpp` `draw()` (lines ~38–41) and `step_transitions()`.
- **Current behavior:** A transitioning tile is drawn in whichever integer cell its floating position currently rounds to. A crate sliding toward cell `(x+1, y)` is sorted as if it were still at `(x, y)` for most of the move, so the destination-side neighbor can incorrectly overdraw/underdraw it mid-move.
- **Proposed fix:** Sort a moving tile by its *destination* cell (or by `position.x + position.y` as a fractional key), and consider drawing the transition sprite after the whole next `sum` row.
- **Impact:** Clean occlusion while crates/boxes slide; matches the reference game's behavior.

### 2.4 [L] Per-tile transition search inside the tile loop

- **Where:** `src/view/world.cpp` `draw()` — for every cell, loops over **all** `tile_transitions` and compares rounded positions.
- **Proposed fix:** Bucket transitions by their current cell into a small `unordered_map`/fixed array rebuilt each frame (there are very few active transitions), or draw transitions in a dedicated pass (see 2.2/2.3).
- **Impact:** Removes an O(cells × transitions) scan per frame; minor today, matters once 2.2/2.3 restructure the passes.

---

## 3. CPU / draw-call performance

### 3.1 [M] `World::get()` copies 32 bytes per cell per frame

- **Where:** `src/view/world.hpp` line 238 (`WorldElement get(usize, usize) const { return world[...] }`); `World::draw()` binds it to a `const&` to a temporary.
- **Proposed fix:** Add a `const WorldElement& get_ref(x, y)` accessor and use it in the draw loop (and `step_animations` already iterates in place — fine).
- **Impact:** Small but free; removes a 32-byte copy × 3600/frame (×4 for the parallel per-tile arrays' worth of struct traffic).

### 3.2 [H] Cache static tiles in per-atlas vertex buffers, redraw only dynamic tiles

- **Where:** `src/view/world.cpp` `draw()`, `src/view/atlas.hpp` `Atlas::draw()` (every visible tile is re-emitted as a `DrawTexturePro` quad each frame).
- **Current behavior:** The scene is ~95% static (level geometry, shadows, gates), yet every visible tile's vertices are rebuilt and re-submitted every frame.
- **Proposed fix:**
  1. Give `World` a per-cell version counter, bumped by `set()`/`unset()`/transition completion.
  2. Maintain per-atlas dynamic vertex buffers (via `rlgl` API or a small custom batch); insert/patch a tile's 4 vertices only when its version changes or when the camera/scale changes.
  3. Each frame: draw the static buffers (one `rlDrawVertexArray` per atlas) + immediate-mode quads for dynamic elements only (player, active transitions, animated tiles, cells in the visible-range fringe).
  - Fallback (simpler): same version-counter idea but re-emit only *changed* tiles into a render texture and blit it (see 4.4).
- **Impact:** Largest CPU win for the steady-state frame (no per-frame vertex emission for static tiles); scales to large/zoomed-out levels.

### 3.3 [L] Animation stepping is time-threshold based

- **Where:** `src/main.cpp` (`GetTime() > anim_step_time + ...`), `World::step_animations()`.
- **Current behavior:** All animated tiles advance in lockstep on a global timer, and stepping is skipped for whole intervals at high refresh rates (steps land on arbitrary frame boundaries), which can make animation frames appear unevenly long.
- **Proposed fix:** Advance each tile based on accumulated `GetFrameTime()` with per-tile phase, or at least use a fixed-timestep accumulator; also skip stepping entirely when no animated tiles are visible (track a count).
- **Impact:** Even animation timing; small CPU savings on levels with few animated tiles.

### 3.4 [L] Hardcoded 60×60 level size

- **Where:** `src/main.cpp` lines 24–25.
- **Proposed fix:** Move to the INI settings (and/or take from the level file header) once 2.1 makes off-screen tiles cheap.
- **Impact:** Enables full-size levels without a source change.

### 3.5 [M] Static cache: dirtiness gating (rebuild/upload only on change)

- **Where:** `src/view/staticcache.cpp` `frame_begin()`, `src/view/world.cpp` `draw()`.
- **Current behavior (3.2 draft):** `draw()` called `rebuild()` unconditionally and every rebuild re-uploaded the whole VBO (~280 KB at 60×60, ~4 MB at 250×250) — the static scene paid a full O(cells) CPU cost every frame even when nothing changed, making the draft *slower* than the old batch path (0.35 ms vs 0.3 ms at 60×60).
- **Proposed fix:** Track `built_`/`uploaded_` flags. `set()`/`unset()`, animation steps and transition completions mark the cache dirty; `frame_begin()` rebuilds + re-uploads only when dirty or when the tile-scale (zoom) signature changes. Camera panning needs no rebuild (the camera lives in the MVP matrix, not in the vertices).
- **Impact:** Steady-state frame drops to O(1) static cost (no rebuild, no upload); makes the 3.2 win real instead of theoretical.

### 3.6a [H] Hologram (semi-transparent shadow) tiles render “more solid” in the static-cache path

- **Where:** the raw static-tile path (`src/view/staticcache.cpp`) vs the batch path; affects `MOVABLE_CRATE_SHADOW` tiles (graphics atlas, 8-bit alpha, avg ≈ 88/255) — the “box holograms”.
- **Current behavior:** user report — during *any* transition (player walking, tile pushing), hologram tiles appear more solid/opaque in the new tree than in the old tree (identical batch-only path). Old tree: normal. The effect is specific to the new raw-GL static path.
- **Root cause (found, batch 9):** `MergedTexture::build` composed the merged atlas with `ImageDrawImage` onto a transparent-black canvas. That alpha-blends each tile against the canvas and shifts every semi-transparent alpha by +1 (128 → 129, verified by CPU per-pixel test), while zeroing RGB on fully-transparent pixels. The raw path therefore drew holograms with alpha 129/255 while the batch path (transitions, old tree) used 128/255 — slightly more solid, on exactly the semi-transparent tiles. Holograms are the only partially-transparent static tiles, which is why only they were noticed.
- **Diagnostic (batch 9):** F9 toggles `World` between the raw static path and a batch-only fallback that reproduces the old tree’s draw loop exactly — an in-place A/B of the two paths in one binary. Kept for verification.
- **Fix (batch 9):** `MergedTexture::build` now copies each atlas into the merged image with a raw `memcpy` (after `ImageFormat` to RGBA8) instead of `ImageDrawImage` — the merged texture is bit-exact for the RGBA8 graphics atlas (verified 0/324 px diff per sprite) and within ±1/channel of GL’s own 5-bit expansion for the RGB5A1 atlases (negligible). Awaiting user visual confirmation.
- **Impact:** correctness of the 3.2 rendering path for semi-transparent tiles.

### 3.6 [M] Static cache: merge static runs into single draw calls

- **Where:** `src/view/world.cpp` `draw()`.
- **Current behavior (3.2 draft):** one `glDrawArrays` per non-empty cell (~790 at 60×60) — no better than the old path's per-quad cost.
- **Proposed fix:** The VBO is laid out in painter's order, so a run of consecutive static cells is one contiguous vertex span — draw each run in a single `glDrawArrays` (minor off-screen overdraw at the visible-rect fringe is GPU-clipped for free). Fast path: no active transitions → skip the visible-range walk entirely and draw the whole VBO in one call.
- **Impact:** ~790 draw calls → 1–2 in the common frame; combined with 3.5 the static cost no longer scales with level size.

---

## 4. Texture / visual quality

### 4.1 [M] No explicit texture filtering — shimmer when zoomed out

- **Where:** `src/view/atlas.hpp` constructor (`LoadTexture` default = point filter).
- **Current behavior:** Point sampling everywhere. Fine at 3–5× upscale, but at zoomed-out scales (< 1×) tiles alias badly.
- **Proposed fix:** Keep point filtering as the default "crisp" mode (with pixel snapping from 1.1), and add a config-driven filter option: `SetTextureFilter(tex, TEXTURE_FILTER_BILINEAR)` for a softer look, and/or `TEXTURE_FILTER_MIPMAPS` (the DDS files already carry a mipmap) when zooming out below 1×.
- **Impact:** Configurable crisp vs. smooth look; removes aliasing in zoomed-out views.

### 4.2 [L] 1-bit alpha (RGB5A1) atlases

- **Where:** `res/a_items.rgb5a1.dds`, `res/s_items.rgb5a1.dds` (see `static/res/`), loaded in `src/view/atlas.hpp`.
- **Current behavior:** Item atlases use 1-bit alpha — hard binary edges, no edge antialiasing or transparency, which amplifies the perceived jitter on item outlines (interacts with 1.1).
- **Proposed fix:** Re-export item atlases with 8-bit alpha (or premultiplied RGBA8) so sprites can have 2–3 px antialiased edges; keep the pixel-art aesthetic by authoring edges accordingly.
- **Impact:** Softer, more stable-looking item outlines at any camera offset.

### 4.3 [L] Flat background clear

- **Where:** `src/main.cpp` `ClearBackground(...)` in the render loop.
- **Proposed fix:** Once a render-texture pipeline exists (4.4): subtle vignette/gradient quad, or a faint tile-grid fade-out at the visible-range edge (fade tiles near the cull boundary by distance) so the world doesn't "end" abruptly at the cull box from 2.1.
- **Impact:** Polished framing of the playfield; hides culling edges.

### 4.4 [M] Render the world into a RenderTexture2D and blit it

- **Where:** entire render loop in `src/main.cpp`; also listed as ongoing work for the future `rlImGui` GUI.
- **Current behavior:** World draws directly to the backbuffer; UI (`DrawText` FPS counter) draws on top.
- **Proposed fix:** Begin a `LoadRenderTexture` at fixed internal resolution, draw the world into it, then blit with a single `DrawTexturePro` (applying the final camera/pixel snap at blit time). UI draws to the backbuffer after the blit.
- **Impact:**
  - One texture blit for the camera → trivially cheap camera transform and a natural home for the pixel-snapping from 1.1;
  - enables post-processing (glow on collectibles, transitions, FX);
  - decouples world resolution from window size (HiDPI-friendly).

---

## 5. Window / display

### 5.1 [M] No HiDPI handling

- **Where:** `src/main.cpp` `InitWindow(WINDOW_W, WINDOW_H, ...)`.
- **Current behavior:** Fixed logical size; on HiDPI displays raylib may report a larger framebuffer while the code assumes 1:1, blurring or misplacing the pixel-snapping work from 1.1.
- **Proposed fix:** `SetConfigFlags(FLAG_WINDOW_HIGHDPI)`, read `GetMonitorWidth/GetWindowHandle` DPI scale, and do pixel snapping in *physical* pixel space (or render at logical resolution into a render texture per 4.4 and upscale).
- **Impact:** Crisp pixel art on HiDPI displays; correct mouse delta scaling for panning.

### 5.2 [L] Non-resizable window / fixed viewport

- **Where:** `src/main.cpp`; `IsometricView` stores a fixed `viewport`.
- **Proposed fix:** `FLAG_WINDOW_RESIZABLE` + handle `WINDOW_RESIZED` to update the viewport and re-center; all culling (2.1) and snapping (1.1) already key off the viewport, so this is mostly wiring.
- **Impact:** Usable at any window size; better for capturing demos.

---

## 6. Measuring it

### 6.1 [L] Add lightweight frame profiling

- **Where:** render loop, `src/main.cpp` (existing `DrawText` FPS counter).
- **Proposed fix:** Time `world.draw()`, camera step, and the blit separately (accumulate into rolling averages, draw next to the FPS counter). Optionally gate behind an INI flag.
- **Impact:** Every item above becomes verifiable with before/after numbers instead of eyeballing; keep the counters cheap (no per-draw-call instrumentation needed).

---

## Suggested order of attack

1. **1.1** pixel-grid snapping — cheapest, biggest visible-jitter win.
2. **1.2 + 1.3** camera/transition lockstep + framerate-independent ease — removes move-time wobble.
3. **2.1** visible-range culling — biggest CPU win, enables larger levels.
4. **3.2** static-tile vertex caching — steady-state CPU floor for large levels.
5. **2.2 / 2.3** elevation & transition z-order — correctness for stacked/moving assets.
6. **4.4 → 4.1/4.2/4.3** render-texture pipeline and texture-quality options.
7. **5.1 / 5.2 / 6.1** display polish and profiling.
