# CHANGES.md — Applied-Edit Log

Tracks edits applied from **TODO.md** (the base document, kept unmodified). Newest batch first.

---

## Batch 10 — 2026-12-13 — Crate pushes and shadow rendering

- Rebuilding the static vertex buffer now clears all cell records. Previously, vacated cells could still point into the repacked buffer. During a push, the renderer could submit the same translucent sprite in multiple draw calls.
- A push leaves the underlying shadow or open gate in its cell, including when pushing from one target directly onto another. Movement checks both coordinates before reading the board. A moving stack advances once per tick.
- The cached renderer sets its initial shader tint explicitly and honors the configured texture filter. The merged texture handle starts at zero.
- Random level generation uses the board width for row indexing.

Run `tests/run_push_test.sh` from the project directory with a display, or use `xvfb-run -a tests/run_push_test.sh`. The test compares cached and F9 frames during three consecutive pushes at 100 and 128 pixels per tile. Resting frames are compared at 128 pixels, where the player scales by an integer factor. It also checks edge collisions and multi-tier transition timing.

---

## Batch 9 — 2026-11-01: camera ease floor frame-rate fix (1.6) + hologram “more solid” fix (3.6a)

Two user-reported issues after the 3.5/3.6 performance verification (>4× FPS at
1200×1024 on 250×250): (1) the camera ease jumps at non-60 FPS in **both**
trees, (2) semi-transparent “hologram” (box-shadow) tiles look more solid during
transitions in the **new** tree only.

### TODO 1.6 — camera ease floor not scaled by dt (fixed, both trees)

- **Root cause:** `SmoothCamera::step()` applied `floor_dist` (≈ 2 screen px,
  tuned per-frame at 60 FPS) as a per-frame *distance* without scaling by `dt`
  → it acted as a minimum *speed* of `floor_dist × FPS` px/s. At the user’s
  ~10 000 FPS (no VSYNC) that is 20 000 px/s — the camera visibly jumps instead
  of crawling. Both trees share the identical `smoothcam.hpp`, hence both were
  affected.
- **Fix:** `floor_step = floor_dist * 60.0f * dt` — the floor is now a constant
  minimum speed (120 px/s at the default), frame-rate independent. Behavior at
  60 FPS is bit-identical to before; at other frame rates the ease now matches
  the 60 FPS feel.
- **Files:** `src/view/smoothcam.hpp` — applied to **both trees** (`sokobox/` and
  `sokobox.old/`, which keeps its role as the A/B reference; this is a camera
  fix, not a logic change).
- **Status:** awaiting user verification (expect smooth crawl at any FPS, no
  jumps; 60 FPS feel unchanged).

### TODO 3.6a — hologram “more solid” during transitions (fixed)

- **Root cause:** `MergedTexture::build` composed the merged atlas with
  `ImageDrawImage` onto a transparent-black canvas. `ImageDrawImage` alpha-blends
  the source tile against the canvas, which shifts every **semi-transparent**
  alpha by +1 (128 → 129) and zeroes RGB on fully-transparent pixels. CPU
  per-pixel test confirmed: all four shadow sprites (40–44) had 128→129 alpha
  on ~224 px each; everything else (opaque/transparent) was unchanged. The raw
  path therefore drew holograms at alpha 129/255 while the batch path
  (transitions, and the whole old tree) used 128/255 — slightly more solid, and
  on exactly the partially-transparent tiles. Holograms are the only
  semi-transparent static tiles in the game, which is why only they were
  visible. The difference is constant (not transition-dependent); it just
  stands out while a push animation draws the eye to the destination hologram.
- **Fix:** `MergedTexture::build` now copies each atlas into the merged canvas
  with a raw row `memcpy` (after `ImageFormat` to RGBA8) instead of
  `ImageDrawImage`. The merged texture is now **bit-exact** for the RGBA8
  graphics atlas (verified 0/324 px diff per sprite, incl. all four shadows)
  and within ±1/channel of GL’s own 5-bit expansion for the RGB5A1 atlases
  (raylib’s `ImageFormat` vs GL’s `(v<<3)|(v>>2)` — negligible, and present
  since the 3.2 draft).
- **Diagnostic kept:** `F9` toggles `World::draw()` between the raw static-cache
  path and a batch-only fallback reproducing the old tree’s draw loop exactly —
  useful to confirm both paths now match.
- **Files:** `src/view/staticcache.cpp` (`MergedTexture::build`: `memcpy` row
  copy replacing `ImageDrawImage`; `#include <cstring>`), `src/view/world.hpp` /
  `src/view/world.cpp` / `src/main.cpp` (F9 toggle from earlier in this batch).
- **Status:** built clean, `static_cache_test` 32/32, `visible_range_test` all
  pass. Awaiting user visual confirmation (hologram solidity should now match
  the old tree in both normal play and F9 mode).

---

## Batch 8 — 2026-11-01: TODO 3.5 + 3.6 — dirtiness gating, segment merging, 250×250 default level

The 3.2 draft measured 0.35 ms vs the old path's 0.3 ms at 60×60: the draft
rebuild + full VBO re-upload ran every frame and drew one `glDrawArrays` per
cell (~790), so it paid strictly more CPU work than the old batch path (which
merged all static quads into 1–2 GL draws). This batch implements the two
draft-deferred optimizations that make the static cost O(1), and raises the
default level to 250×250 (same generation algorithm) to stress-test scaling.

### TODO 3.5 — dirtiness gating
- `StaticTileCache` now tracks `built_` (CPU vertices/cells valid) and
  `uploaded_` (VBO matches vertices) instead of a single `dirty_` flag.
- `frame_begin(world, iso, merged)` is the single per-frame entry point:
  it stores the camera, detects zoom via a tile-scale signature (zoom has no
  explicit hook), and rebuilds / re-uploads only when needed.
- `set()`/`unset()` and `note_anim_step()` mark both flags false;
  `step_transitions()` now marks dirty instead of calling `rebuild()`
  directly. Camera panning needs no rebuild (camera is in the MVP matrix).

### TODO 3.6 — segment merging + fast path
- `World::draw()` accumulates runs of consecutive static cells (the VBO is
  laid out in painter's order, so a run is one contiguous vertex span) and
  flushes each run as a single `glDrawArrays`. Runs break at transition
cells (which go on the batch path), preserving the old interleaving order
  exactly (a cell's static content still draws before its transitions).
- Fast path: when there are no active transitions, the visible-range walk is
  skipped entirely and the whole VBO draws in one call (off-screen quads are
  GPU-clipped for nearly free).

### Default level 250×250
- `src/main.cpp`: `LEVEL_W`/`LEVEL_H` 60 → 250, same random-generation
  loop. Note: the generation loop's y-coordinate `i / LEVEL_H` should
  strictly be `i / LEVEL_W`; the two coincide while the level is square,
  so behavior is unchanged at 250×250. Left untouched per "same generation
  algorithm".

### Cleanup
- Removed unused `World::rebuild_cache()` and `StaticTileCache::flush_batch()`.
- `upload()` guards the empty-VBO edge (no non-empty cells).

### Status
- Clean build (zero warnings); `static_cache_test` 32/32; `visible_range_test`
  passes. Awaiting user visual + performance verification (expect flat draw
  time as level size grows; steady-state frames now pay no rebuild/upload).

---

## Batch 7 — 2026-11-01: TODO 3.2 draft — static-tile vertex cache (merged texture + unified VBO + segment draws)

Scope: rendering path only. `World::draw()` now emits every static (non-
transition) tile once into a single VBO, uploaded to the GPU, and drawn with
raw `glDrawArrays` segments interleaved in painter's order with the
batch-path transition tiles.

### Draft simplifications (known, deliberate)
- The cache rebuilds every frame (no dirtiness tracking yet).
- The full VBO re-uploads every frame (no partial updates yet).
- Transitions keep their approximate z-order (bucketed by rounded cell).

### Files
- `src/view/staticcache.hpp` / `staticcache.cpp` (new): `MergedTexture` (all
  four atlases blitted into one horizontal-row RGBA32 texture), `StaticTileCache`
  (VBO/VAO of 20-byte `CacheVertex` quads, per-cell offset/count records, raw
  draw state management).
- `src/view/world.hpp` / `world.cpp`: `World` owns the cache + merged texture;
  `draw()` = rebuild → bucket/sort transitions → `begin_raw_draw()` → iterate
  visible cells in painter's order (raw segment per cell + batch transitions)
  → `end_raw_draw()`.
- `src/main.cpp`: builds the `MergedTexture` from the four atlases and passes
  it to the `World` constructor.
- `src/view/atlas.hpp`: `sprite_rect` public, added `atlas_cols()`.
- `src/view/isoview.hpp`: accessors for the cache (`atlas_count`, `atlas`,
  `tile_scale`, `atlas_ref`, `get_position`).
- `tests/static_cache_test.cpp` (new, standalone): 28 assertions over the
  lattice/UV/winding math — ALL PASS.
- `tests/mvp_poc.py` (new, stdlib-only Python): replicates raylib's
  `rlMatrixMultiply`/`rlOrtho` exactly and proves the raw-path MVP formula
  `mvp = rlMatrixMultiply(T(camera), mvp_dyn)` maps lattice points back to the
  original screen pixel (dynamic identity, A/B order check, 25×25 sweep) —
  ALL CHECKS PASSED.

### Bug found + fixed: static tiles invisible (user report: "only transitions visible")

The PoC + reading `rlgl.h` `rlDrawRenderBatch` (the body of
`rlDrawRenderBatchActive`) pinpointed three GL-state bugs in the raw path:

1. **Shader never enabled.** The batch flush ends with `glUseProgram(0)`
   (plus `glBindVertexArray(0)` / `glBindTexture(0)`), and `begin_raw_draw()`
   never re-enabled a program — so `rlDrawVertexArray` drew with no active
   shader. Fix: `rlEnableShader(rlGetShaderIdDefault())` in `begin_raw_draw()`
   and matching `rlDisableShader()` in `end_raw_draw()`.
2. **Wrong uniform location.** `rlSetUniformMatrix(6, mvp)` passed the
   `RL_SHADER_LOC_MATRIX_MVP` enum value (6) as if it were a GL uniform
   location. Fix: `rlSetUniformMatrix(rlGetShaderLocsDefault()[6], mvp)`.
3. **Interleaving dropped raw state.** `World::draw()` entered the raw path
   once; after the first transition cell `end_raw_draw()` unbound the VAO and
   later static segments drew with no VAO. Fix: re-enter `begin_raw_draw()`
   (which flushes the just-drawn transitions, keeping painter's order) before
   the next static segment when not already in raw mode.

Also removed the temporary `fprintf` debug instrumentation from the cache.

### Second round (still "no tiles, only transitions")

1. **Attribute arrays never enabled.** `rlSetVertexAttribute` only calls
   `glVertexAttribPointer`; raylib's own batch VAO calls
   `glEnableVertexAttribArray` separately. Without it every vertex reads the
   default (0,0,0,1) and the whole scene collapses to a single point at the
   origin. Fix: `rlEnableVertexAttribute(0/1/3)` in `bind_attributes()`.
2. **4-vertex quads under `GL_TRIANGLES`.** `rlDrawVertexArray` is
   `glDrawArrays(GL_TRIANGLES, …)`, so a 4-vertex quad draws one triangle and
   drops the 4th vertex. Fix: emit 6 vertices per quad (two CCW triangles:
   TL BL BR, TL BR TR) — the same conversion the batch path does with its
   index buffer.
3. **VBO cannot grow.** The draft re-uploads the whole VBO with
   `glBufferSubData`, which fails (GL_INVALID_VALUE) if the new data exceeds
   the size from `glBufferData` — e.g. when a transition finishes and adds
   tiles. Fix: reallocate the VBO and re-run `bind_attributes()` when the
   vertex count changes (VAO attribute pointers bind to the buffer object,
   not its data).

Cleanup: removed the unused `dynamic_`/`CacheDynTier`/`reemit_dynamic`
draft leftovers (the full-rebuild-every-frame approach supersedes them).
Test updated for the 6-vertex quads (32 assertions, all pass).

### Third round (tall box tip one tile too low)

The raw path's `continue` on `SKIP` tiers skipped their `up_count`
increment, while the batch path (`draw_tile_stack`) bumps `up_count` for
EVERY non-END tier — a SKIP placeholder occupies a level without drawing.
Any elevated tier above a SKIP therefore rendered one level too low (the
generated "tall box" 3-stack; plain 4-box stacks have no SKIP and matched).
Fix: `rebuild()` now mirrors `draw_tile_stack`'s loop exactly — compute
`elevated` for every tier, emit the quad only for non-SKIP tiers, and always
`up_count += elevated ? 1 : 0`.

Clean rebuild (zero warnings), `static_cache_test` 32/32. Awaiting user
visual confirmation.

### Attribute-layout note (verified, no change needed)

The default shader force-binds its attributes via `glBindAttribLocation` to
fixed locations (POSITION=0, TEXCOORD=1, NORMAL=2, COLOR=3). The cache VAO
uses 0 (2×f32 pos), 1 (2×f32 uv), 3 (4×u8 normalized color) — a match; the
2-component position is legal (z defaults to 0.0, same as the batch path).

### Verification
- Clean rebuild, zero warnings (`-Wall -Wextra -Wpedantic`).
- `tests/static_cache_test.cpp`: 28 passed, 0 failed.
- `tests/visible_range_test.cpp`: ALL PASSED.
- `tests/mvp_poc.py`: ALL CHECKS PASSED.
- Headless run: expected segfault after GLFW display failure (no X), as before.
- **Awaiting user visual verification on a display.**

---

## Batch 6 — 2026-10-28: dropped the legacy camera modes (user-directed cleanup)

Scope: camera/position plumbing only. No behavior change at the shipped defaults
(`SNAP_PIXELS = true`, `CAMERA_BRESENHAM = true` were the INI values, so the
remaining path is the one that was running).

### Context

User: "no need to maintain older camera modes other than the currently working one
(the linearly moving one during ease with full stop, and no jitter combination)."
The working mode is the Bresenham-quantized integer-pixel camera with the
~1 px/frame ease floor. The sub-pixel (SNAP_PIXELS = false) mode and the
absolute-position snap mode (CAMERA_BRESENHAM = false) are removed.

### Changes

#### `src/view/isoview.hpp`
- Removed the `snap` and `bresenham` flags, `set_snap()`, `set_bresenham()`, and
  the dead `update_pos()` (never called — only a comment in `main.cpp` mentioned it).
- `center_view_on()`: the `!snap` and absolute-snap branches are gone. Only the
  Bresenham per-frame DELTA path remains, plus the first-frame integer snap
  (unchanged from the old `else` branch).
- `step_camera()`: the ~1 px/frame ease floor now applies unconditionally (it was
  gated on `snap and bresenham`).

#### `src/view/atlas.hpp`
- Removed the `snap` flag and `set_snap()`. Both `draw()` overloads always round
  destinations to the pixel grid (the old `snap ? round : identity` ternary is a
  plain `std::round` now).

#### `src/main.cpp`
- No longer reads `SNAP_PIXELS` / `CAMERA_BRESENHAM`; all `set_snap()` /`set_bresenham()` calls removed.
- Updated the stale `update_pos()` comment in the mouse-pan branch.

#### `static/sokobox.ini`
- Removed the `SNAP_PIXELS` and `CAMERA_BRESENHAM` keys (clean config page).

### Why this matters for TODO 3.2

The camera position is now **guaranteed integer** at all times. The planned vertex
 cache (merged texture + unified VBO) relies on that for exact pixel identity
 between the cached raw-draw path and the dynamic batch path: integer camera +
integer tile lattice (batch 2) ⇒ both paths produce bit-identical screen quads with
point filtering.

### Verification

- Clean rebuild, no warnings (`-Wall -Wextra -Wpedantic`).
- `tests/visible_range_test.cpp`: ALL PASSED (replicates the unchanged
  `to_isometric` math).
- Runtime: reaches the expected headless segfault (no X display) after loading all
  four atlases.

---

## Batch 5 — 2026-10-28: draw-loop efficiency (TODO 2.4; 2.2/2.3 re-scoped)

Scope: `World::draw()` / `World::draw_tile_stack()` only. No render-output or logic changes.

### Context

User re-scoped the z-order items as *efficiency* improvements to the render
algorithm ("there isn't necessarily a bug"), with the guidance to favor simplicity
and code readability over marginal gains. Elevation model clarified: elevated tiles
render stacked on top of the base diamond — each elevated tier shifts its sprite
straight up by one tile unit (50 screen px at `TILES_SCALE = 100`).

Analysis of the per-frame draw pass (before this batch):

- Visible box = 272 cells; level generation fills only ~1/6 of interior cells + the
  border walls → ~200 of the 272 box cells are empty every frame.
- Per cell: element load, a `draw_tile_stack` call (no-op for empty), a float
  position check for the player, and an O(N) float scan over *all* tile transitions
  (TODO 2.4).
- Per sprite: the elevation predicate evaluated **twice** per tier (up to 3
  sub-calls each), the iso transform, the cull, then `DrawTexturePro`.
- The dominant cost is the ~150 visible `DrawTexturePro` calls — that is TODO 3.2
  (vertex caching), the next batch. This batch takes the cheap slice and leaves the
  expensive part untouched.

### Changes

#### TODO 2.4 — round transitions once per frame; per-cell binary search

- **Files:** `src/view/world.hpp` (private `struct DrawCell` + `mutable std::vector<DrawCell> draw_cells` scratch member), `src/view/world.cpp` (`draw()`)
- **Change:** before the painter's-order loop, `draw()` rounds each active
  transition's position **once per frame** (previously once per visible cell: 272 × N
  float adds + int casts per frame) and appends a `{cell_idx, &transition}` entry.
  The player is folded into the same bucket (it was a separate per-cell float check).
  The list is insertion-sorted (stable; a handful of entries; no per-frame
  allocation — capacity persists) and each cell finds its transitions as a
  contiguous range via a small binary search + range scan.
- **Draw order unchanged:** player first, then tile transitions in move order, all
  after the stack of the rounded cell. (The stable insertion sort preserves that.)
- **Why a bucket instead of a cheaper scan:** it is the same information the old scan
  computed, rounded once instead of 272×N times, and it enables the empty-cell skip
  below without a second float check.

#### Empty-cell skip

- **Files:** `src/view/world.cpp` (`draw()`)
- **Change:** `if (elem.empty() and no transition bucketed here) continue;` — empty
  cells (~78 % of the level) skip the stack call and all remaining per-cell work.
  A `!elem.empty()` guard also skips the no-op `draw_tile_stack` call for cells that
  *do* host a transition.
- **Correctness:** a moving crate's source cell is `unset()` immediately when the
  move starts (`actionmgr.cpp`), and its destination is written only at transition
  end (`on_end`) — so an empty cell can host an active transition, which is exactly
  what the bucket check covers. A visible transition's rounded cell is always inside
  the visible box (box padding is ≥ 1 tile on every side), so no transition is lost
  to culling — identical to before, where the scan was also inside the box loop.

#### `draw_tile_stack` — elevation predicate evaluated once per tier

- **Files:** `src/view/world.cpp`
- **Change:** `elevated = !(is_walkable(i) or is_player(i) or is_walkable_movable_stack(i))`
  is computed once per tier and used for both the destination offset and
  `up_count += elevated ? 1.0f : 0.0f`. The same 3-predicate expression was
  evaluated twice per tier before (ternary + increment). Behavior identical; the
  elevation semantics (tiers stack on top of the base diamond) are now documented
  at the use site.

### Deliberately not done (with reasons)

- **TODO 2.2 (same-sum overdraw of elevated tiles) / 2.3 (motion tiles sorted by
  fractional position) as a two-pass or per-frame fractional-depth sort:** both add
  work (a second full pass over the box, or a per-frame sort of visible elevated
  items) — not an efficiency win at this scale. The 2.2 overdraw region requires a
  3+-tier stack adjacent to a same-sum cell; no visible glitch reported with current
  assets/levels. Revisit if new art or levels produce one.
- **Non-empty-cell index list (iterate ~60 filled cells instead of 272 box cells):**
  a gain comparable to the empty-cell skip, but it adds state that must be kept
  consistent in `set()`/`unset()`/`clear()`/`resize()` *and* after serialization
  (which writes `world` directly, bypassing `set()`). Not worth the invariants here.
- **Caching `tsx`/`tsy` in `to_isometric` (recomputed per sprite):** saves ~1–2 µs
  per frame but touches the precision-critical code from batch 2. Deferred.

### Verification

- Clean rebuild from scratch: zero warnings (`-Wall -Wextra -Wpedantic`).
- `tests/visible_range_test.cpp` (formulas unchanged): ALL PASSED.
- Visual (needs a display): crate/player movement must occlude exactly as before —
  the moving sprite slides over the stack of the cell it is currently rounded onto,
  and lands on the destination stack when the move ends.
- **Measured (maintainer, 2026-10-28):** fully zoomed out over the whole random map
  (worst case: nearly all filled cells visible), `world.draw` ≈ 0.35 ms, slightly
  below the pre-batch value. **Decision:** the draw loop is left as-is — the
  remaining restructures (2.2/2.3 depth sort, non-empty index list) were assessed
  above as not worth their complexity at this cost level. Steady-state CPU floor
  work continues with TODO 3.2 (vertex caching), the next batch.

---

## Batch 4 — 2026-10-28: `CAMERA_BRESENHAM` (zig-zag fix) + new crisp defaults + clean INI

Scope: rendering option + default. No logic changes.

### Context

Visual check after batch 3 — both offered looks were rejected:

- `SNAP_PIXELS = true` (crisp, absolute position rounding): "the camera moves in a
  **zig-zag path** toward the player, only incrementing in **pixel units**, both very
  noticeable at the **start and end of the ease**", worse when zoomed in.
- `TEXTURE_FILTER_LINEAR = true`: "sprites are **extremely blurry**" — at 5.556×
  magnification bilinear smears every edge by a full texel (≈ 5.5 screen px of soft
  ramp). Not worth the trade in a pixel-art game.
- Stated fallback preference: **both flags false** (smooth sub-pixel camera + point
  filtering = light shimmer).

### Reasoning — is there a way out of the crisp-vs-smooth tradeoff?

- **Fundamental:** with point filtering each screen pixel shows exactly one source
  texel, so the art is always an exact resample onto the screen pixel grid. A sub-pixel
  camera offset is a *resampling phase*; as it sweeps, individual pixels switch texel
  → shimmer of ≤ 0.5 px amplitude. **Crisp + fully smooth + point-sampling is not
  simultaneously achievable** — something must either step (quantize) or blend (soften).
- **Atlas upscaling (maintainer's proposal): a no-op, verified.** With integer-duplicate
  upscaling + point filtering the rendered image is *bit-identical* to the original:
  the duplicated texel grid is a superset of the original, and the nearest duplicated
  texel always has the same color as the nearest original texel. Standalone test
  (`/tmp/upscale_test.c`): 0/100 000 differing pixels for 2× and 3× duplication over all
  sub-pixel phases. The shimmer is set by the *final* magnification (100/18 = 5.556×),
  not the storage size. (Setting `TILES_SCALE` to a multiple of 18, e.g. 90/108, gives
  integer magnification → a cleaner *static* upscale, same shimmer amplitude; testable
  with the existing flag.)
- **The real escape in the crisp camp: quantize the *velocity*, not the *position*.**
  The zig-zag is caused by rounding the absolute position per-axis every frame: a
  decaying exponential ease then renders as coarse irregular steps at the start and
  sparse, axis-separated 1-px hops at the tail. Bresenham stepping (round the per-frame
  delta, carry the fractional remainder) keeps the path a straight staircase with an
  exact average velocity; a ~1 px/frame floor on the ease turns the tail into a uniform
  crawl. Cost: the exponential ease-out tail becomes a constant crawl (feel change).

### Change

- **Files:** `src/view/smoothcam.hpp`, `src/view/isoview.hpp`, `src/main.cpp`,
  `static/sokobox.ini`
- `SmoothCamera::step(f32 dt, f32 floor_dist = 0.0f)`: new optional per-frame minimum
  step (clamped so it never overshoots the target; dead-zone snap unchanged).
- `IsometricView`: new `bresenham` member + `set_bresenham()` (only effective with
  `snap`). `center_view_on()` now has three branches: no snap → continuous sub-pixel
  position; snap + bresenham (after the first frame) → per-frame delta quantized with
  error carry (`position += round(delta + carry)`, carry updated); otherwise → absolute
  `round()` (batch-3 behavior, carry reset). `step_camera()` passes a floor of
  `2/(tscale·tsize)` world units ≈ 1 screen px/frame at any zoom when snapping +
  bresenham are both on (one world tile spans `tscale·tsize` px but only half of that
  per world unit on the isometric x-axis).
- `main.cpp`: reads `CAMERA_BRESENHAM`, applies
  `isometric.set_bresenham(SNAP_PIXELS and CAMERA_BRESENHAM)`.
- **`static/sokobox.ini`: default reverted — `SNAP_PIXELS = false`** (maintainer's
  preferred baseline; with the exact batch-2 lattice this is the *minimum possible*
  point-sampling shimmer: uniform, all tiles in lockstep, no per-tile desync). New key
  `CAMERA_BRESENHAM = false`. Comments updated (bilinear too soft at this magnification;
  bresenham semantics + cost).

### Verification status (batch 4)

- **Build:** clean from scratch, `-Wall -Wextra -Wpedantic`, zero compile warnings.
- **Math:** `tests/visible_range_test.cpp` re-run — all passed (culling formulas
  unchanged). Upscale no-op verified as above (0/100 000 px differ, 2× and 3×).
- **Visual:** tested by the maintainer against the three-config matrix below → see
  "Decision" for the outcome.

### Decision (2026-10-28, after visual test of all three configs)

1. `SNAP_PIXELS = false` + `TEXTURE_FILTER_LINEAR = false` (smooth, point):
   still jitters. The per-tile shiver is gone, but the point-sampled upscale leaves
   "pixel uncertainty when rendered per tile" — individual pixels switch texel as the
   sub-pixel phase sweeps (exactly the resampling-phase shimmer predicted above).
2. `SNAP_PIXELS = true` + `CAMERA_BRESENHAM = false` (crisp, absolute rounding):
   too zig-zag prone — "the camera shouldn't move matching the pixel layout, but
   provide a clean experience".
3. `SNAP_PIXELS = true` + `CAMERA_BRESENHAM = true` (crisp, Bresenham + floor):
   **definitely looks the best.** The maintainer accepts that the final ease reaches
   linear (the ~1 px/frame floor) and eventually stops (dead-zone snap).

**New defaults: `SNAP_PIXELS = true`, `CAMERA_BRESENHAM = true`** (option 3). The
initial flip to `SNAP_PIXELS = false` in this batch was the fallback pending this test
and is superseded. `TEXTURE_FILTER_LINEAR` stays `false` (bilinear at 5.556× remains
rejected — too soft).

### INI comments moved here (the INI is now a clean config page)

The settings remain in `static/sokobox.ini`; their explanatory comments now live here:

- `TEXTURE_FILTER_LINEAR`: `true` = bilinear texture filtering (softer), `false` =
  point filtering (crisp pixel art). At the current magnification (100/18 ≈ 5.556×)
  bilinear softens every edge by a full texel (≈ 5.5 screen px) — too blurry for pixel
  art; keep `false`.
- `SNAP_PIXELS`: `true` = snap all rendering to the integer pixel grid — crisp, no
  shimmer, camera/sprite motion steps in 1-px increments. `false` = smooth sub-pixel
  camera — no staircase, tiles never desync (exact tile lattice); with point filtering
  the upscaled art shows light per-pixel "uncertainty" as it slides (uniform, ~0.5 px —
  the minimum possible with point sampling).
- `CAMERA_BRESENHAM`: only effective with `SNAP_PIXELS = true`. Quantize the
  per-frame camera STEP (Bresenham, with error carry) instead of the absolute position,
  and never ease below ~1 px/frame: the camera path stays a straight staircase and the
  tail is a uniform 1-px crawl instead of coarse/sparse per-axis hops (the "zig-zag");
  cost: the exponential ease-out tail becomes a constant crawl (accepted).

---

## Batch 2 — 2026-10-27: float-precision root-cause fix for tile shiver

Scope: rendering precision only. Follow-up to the batch-1 visual check.

### Diagnosis

Visual check after batch 1: the shiver was **still present** — during the camera's
slow ease-out, individual tiles shifted 1 px relative to their neighbors, deterministically
(phase-locked to camera position, not random).

Root cause measured (replicating the exact float op sequence of the old `to_isometric`):
`tscale*tsize` is inexact in float (`100.0f/18.0f*18.0f = 99.999996f` for the 18 px
graphics atlas), so every tile origin carried a coordinate-dependent residue of up to
**±5e-4 px** vs the ideal 50/25-px lattice. Combined with the per-tile `round()` in
`Atlas::draw` (TODO 1.1), each tile crossed its 1-px snap threshold at a slightly
different camera offset — the flip points of all 3600 tiles were spread over ~0.001 px
of camera travel. During the slow tail of the ease-out (velocity < 0.001 px/frame)
individual tiles therefore snapped on *different frames* → the observed per-tile shiver.
(32-px atlases are unaffected: `100/32 = 3.125` is exact in binary.)

### Fix 1 — exact lattice in `to_isometric` (the real root cause)

- **Files:** `src/view/isoview.hpp`
- **Change:** `to_isometric(x, y, atlas_idx)` now takes **raw grid coordinates** (callers
  `draw_tile`/`center_view_on` no longer pre-multiply by `tscale`) and computes the
  screen offset in `double` using `round(tsize * tscale)` as the on-screen tile size.
  All origins are now **exact** multiples of 0.125 px (50/25-px lattice; 0.25-tile
  transition steps are exact in binary too).
- **Verified:** standalone check of the exact new op order over all 2401×2401 grid
  points (integers + 0.25 steps, both axes): max residue **0.0 px** (was up to 4.9e-4 px).

### Fix 2 — pixel-snapped view position (rigid-body scene)

- **Files:** `src/view/isoview.hpp`
- **Change:** `center_view_on()` and `update_pos()` now round `position` to whole
  pixels. The camera still eases continuously in world space, but the rendered scene is
  a rigid body that moves in uniform 1-px steps (gaps grow as the ease decays) — every
  tile snaps on the same frame by construction. Mouse panning steps 1 px, too.
- **Note:** the per-tile `round()` in `Atlas::draw` (batch 1) is kept: it is now a
  no-op for static tiles and acts as a 1-px quantizer for 0.25-step transition sprites
  (12.5-px steps render as alternating 13/12 px — normal for pixel-art stepping).

### Fix 3 — `visible_range` inverse aligned with the true forward transform

- **Files:** `src/view/isoview.hpp`, `tests/visible_range_test.cpp`
- **Change:** the inverse used `+2*qh` where the true forward transform is
  `sy = qh*(gx+gy-1) + py`, so the exact inverse is `+1*qh`. The old value added one
  harmless slack ring (culling was still correct); now the box matches the math exactly.
  The test's duplicated forward/inverse formulas had the same self-consistent 25-px
  offset and are aligned with reality as well.
- **Verified:** `tests/visible_range_test.cpp` re-run: inverse round-trip, 20 000 random
  camera positions (zero mis-culled tiles), painter's-order subsequence, degenerate
  case — all passed. Default camera still 3600 → 272 cells.

### Verification status (batch 2)

- **Build:** clean from scratch (`rm -rf build && ./build.sh`, ninja, C++11,
  `-Wall -Wextra -Wpedantic`, no warnings). Headless run segfaults after asset load as
  before (no X on the build host) — not a code regression.
- **Math:** exact-lattice check + visible-range test as above.
- **Visual:** pending — needs a real display. Expected: during the ease-out the whole
  scene now steps 1 px at a time as a single rigid body (no individual tile pops);
  the stepping decays in time (steps get further apart) instead of per-tile jitter.

---

## Batch 3 — 2026-10-27: config-gated sub-pixel camera (`SNAP_PIXELS`)

Scope: rendering option only. Default behavior unchanged.

### Context

Visual check after batch 2: the per-tile shiver is **gone**, but the 1-px position
snapping quantizes the camera ease into a visible "staircase" (move–pause–move with
growing gaps), especially zoomed in (the ease covers more pixels, so more steps and a
longer tail). The question: can the camera interpolate sub-pixel without bringing back
the jitter?

### Analysis (why the jitter does not come back)

The batch-2 jitter was caused by the per-tile float residue (up to ±5e-4 px), not by
snapping itself. With the exact tile lattice, every tile origin is `integer + P` where
`P` is the shared camera offset — so at *any* sub-pixel `P`, all tiles move in perfect
lockstep; the per-tile `round()` in `Atlas::draw` is a mathematical no-op for static
tiles even when `P` is continuous. What sub-pixel motion *does* reintroduce is the
other, older effect: point-sampled upscaled art shimmers as its texel grid slides
sub-pixel (the reason TODO 1.1 added snapping). Bilinear filtering (TODO 4.1) removes
that shimmer at the cost of a slightly softer look.

### Change

- **Files:** `src/view/isoview.hpp` (new `snap` member + `set_snap()`, conditional
  rounding in `center_view_on()`/`update_pos()`), `src/view/atlas.hpp` (new `snap`
  member + `set_snap()`, conditional origin rounding in both `draw()` overloads),
  `src/main.cpp` (reads + applies the setting), `static/sokobox.ini` (new key)
- **New setting `SNAP_PIXELS` under `[Settings.Isometric]` (default `true` = current
  crisp behavior):**
  - `true`: everything on the integer pixel grid — crisp, no shimmer, 1-px-step camera.
  - `false`: fully smooth sub-pixel camera (tiles stay perfectly locked). With point
    filtering the art shimmers as it slides → combine with `TEXTURE_FILTER_LINEAR = true`
    for the clean smooth-but-soft look.
- **Also fixed:** two `-Wnarrowing` warnings in the batch-2 `to_isometric` (double →
  f32 brace-init) via explicit `static_cast` — the compile is warning-free again.

### Verification status (batch 3)

- **Build:** clean from scratch, `-Wall -Wextra -Wpedantic`, zero compile warnings.
- **Math:** `tests/visible_range_test.cpp` re-run — all passed (formulas unchanged).
- **Visual:** pending — default (`true`) must look exactly like the batch-2 build;
  `false` + `TEXTURE_FILTER_LINEAR = true` = smooth camera, soft art; `false` alone =
  smooth camera with point-sampling shimmer (expected tradeoff, not a bug).

---

## Batch 1 — 2026-10-27: low-complexity performance & graphics fixes

Scope: performance/graphics only. Logic/game-behavior items (TODO 2.2, 2.3, 3.2, 3.3, 4.4, …) are untouched.

### TODO 1.1 — Pixel-grid snapping of sprite destinations

- **Files:** `src/view/atlas.hpp`
- **Change:** both `Atlas::draw` overloads now round the destination origin **and** size to whole pixels before `DrawTexturePro` (`std::round`). Added `#include <cmath>`.
- **Why:** point-sampled 18–32 px source tiles upscaled ~3–5× shimmer pixel-by-pixel under sub-pixel camera motion. All tiles share one global offset, so snapping keeps them aligned with each other (no seams).
- **Verified:** compiles clean. Visual check pending (see "Verification" below).

### TODO 1.2 — ~~Camera follows the smooth player transition position~~ **REVERTED after visual test (2026-10-27)**

- **Files:** `src/main.cpp` (camera target), `src/view/world.hpp` (accessor added, then removed again)
- **Original change:** during a move the camera target was the stair-stepped `player_transition.position` (8 steps of 0.25 tile per move).
- **Why reverted:** the exponential ease (1.3) chasing a stair-cased target produces a sawtooth scene velocity (fast right after each step, decaying in between) at the transition step frequency (~20 Hz). With pixel snapping (1.1) the scene's 1-px steps cluster after each step and stall between them — visible as the rendered tiles *shivering* while walking; mouse panning (continuous target) looked fine. The target now stays the player's destination cell: constant during a move → monotonic ease, no pulse, and the reference framing (camera leads the sprite, player near center).
- **Status:** TODO 1.2 remains open in TODO.md. A proper smooth-follow would need the *sprite rendering* interpolated between transition steps as well (render-only sub-stepping), plus a tighter/faster ease so sustained walking doesn't trail far behind — a larger, game-feel-affecting change, deferred.

### TODO 1.3 — Frame-rate independent camera easing

- **Files:** `src/view/smoothcam.hpp`, `src/view/isoview.hpp`, `src/main.cpp`
- **Change:** `SmoothCamera::step(dt)` is now a true exponential ease `pos += diff * (1 - exp(-EASE_RATE * dt))` with `EASE_RATE = 1.2` (~same time-constant as the old 60 fps tuning) and a 0.002-tile dead zone (the old dead zone was 0.22 tiles, i.e. the camera stopped ~22 px short of center). `step_camera`'s parameter is now frame time in seconds; `update_scale`/`update_camera` pass `0.0f` ("recenter only, no motion"), so wheel-zoom and mouse-pan recenter immediately. `main` calls `step_camera(GetFrameTime(), 0)`.
- **Why:** old code clamped the *squared* distance and scaled by `GetFrameTime()/0.016` — ease speed depended on frame rate and had a non-monotonic velocity profile.
- **Verified:** compiles clean. Feel needs a visual check.

### TODO 1.4 — Removed duplicated pan path

- **Files:** `src/main.cpp`
- **Change:** deleted `isometric.update_pos(GetMouseDelta())` from the LMB-pan branch.
- **Why:** `step_camera()` → `center_view_on()` overwrote `position` from the camera every frame, so the screen-space offset never survived a frame; panning is now camera-only.
- **Verified:** compiles clean.

### TODO 2.1 — Visible-tile-box culling (biggest CPU win)

- **Files:** `src/view/isoview.hpp` (new `TileRange` + `IsometricView::visible_range()`), `src/view/world.cpp` (`World::draw()` loop)
- **Change:** `World::draw()` no longer iterates all `w*h` cells. It computes the tile-space bounding box that can intersect the padded viewport via a coarse inverse of `to_isometric()` and runs the same painter's-order loop (`sum` ascending, `x` ascending) only over that box. Per-tile culling in `draw_tile()` remains as a safety net.
- **Padding (origin space):** x ±2 half-tiles, top −4 quarter-tiles, bottom +14 quarter-tiles — a 100×100 px sprite extends 100 px below its origin, and elevated stacks shift sprites up by up to ~250 px, so tiles whose origin is *below* the screen can still be visible. (The first draft of the padding was too small; the unit test below caught it.)
- **Verified:**
  - `tests/visible_range_test.cpp` (standalone, no raylib; `g++ -O2 -std=c++11 tests/visible_range_test.cpp && ./a.out`): inverse-transform round-trip; 20 000 random camera positions checked against an exact visibility model (sprite rect + 6 elevation levels) with **zero** mis-culled tiles; new loop is an exact order-preserving subsequence of the old loop; degenerate off-level camera → empty loop.
  - Default camera: 3600 → **272** cells iterated (~13×).
  - No tiles popping in/out at screen edges needs a visual check (pan to level borders, especially tall stacks near the bottom edge).

### TODO 3.1 — Reference accessor for the draw path

- **Files:** `src/view/world.hpp` (new `World::get_ref()`), `src/view/world.cpp` (used in `draw()`)
- **Change:** `draw()` binds a `const WorldElement&` from the array instead of copying the 32-byte struct per cell (the old `const&` bound to a temporary).
- **Verified:** compiles clean.

### TODO 4.1 — Optional bilinear texture filtering

- **Files:** `src/view/atlas.hpp` (new `Atlas::set_filter()`), `src/main.cpp` (config read + apply to all four atlases), `static/sokobox.ini` (new `TEXTURE_FILTER_LINEAR` under `[Settings.Isometric]`)
- **Change:** config-gated `SetTextureFilter(TEXTURE_FILTER_BILINEAR)`. **Default `false`** = current crisp point-sampled look, so behavior is unchanged unless enabled in `build/sokobox.ini`.
- **Verified:** compiles clean; default path identical to before.

### TODO 6.1 — Lightweight draw-pass profiling

- **Files:** `src/main.cpp`
- **Change:** `world.draw()` is timed with `GetTime()` and drawn under the FPS counter as `world.draw: X.XX ms`.
- **Verified:** compiles clean; shows live in the HUD.

### New file

- `tests/visible_range_test.cpp` — standalone unit test for the TODO 2.1 math (duplicates the `visible_range`/loop formulas; no raylib or project headers needed).

## Verification status

- **Build:** clean from scratch (`rm -rf build && ./build.sh`, ninja, C++11, `-Wall -Wextra -Wpedantic`, no warnings); rebuilt after the 1.2 revert.
- **Math:** verified as above (test passed; found and fixed one real padding bug).
- **Visual:** pending — requires a real display (the binary segfaults headless after asset load). Checklist handed to the maintainer with this batch.

## No changes applied (still in TODO.md)

TODO 1.2 (reverted, needs render-interpolation rework), 1.5, 2.2, 2.3 (re-scoped as efficiency in batch 5 — deferred with reasons), 3.2, 3.3, 3.4, 4.2, 4.3, 4.4, 5.1, 5.2.
