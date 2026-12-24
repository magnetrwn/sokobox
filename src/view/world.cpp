#include "world.hpp"
#include <algorithm>

constexpr static auto END = WorldElement::END;
constexpr static auto SKIP = WorldElement::SKIP;

// NOTE: walkable tiles are not elevated, so that stacking tiles with walkable tiles allow walkable behavior (like a box with a box shadow)
void World::draw_tile_stack(const WorldElement& elem, f32_2 position) const {
    f32 up_count = 0.0f;
    for (i64 i = 0; i < elem.stacked_tiles.size() and elem.stacked_tiles[i] != END; ++i) {
        const bool elevated = !(elem.is_walkable(i) or elem.is_player(i) or elem.has_floor_overlay());
        if (elem.stacked_tiles[i] != SKIP)
            iso.draw_tile(
                elem.atlas(i),
                elem.stacked_tiles[i] + elem.anim_step[i],
                elevated
                  ? f32_2{ position.x - up_count, position.y - up_count }
                  : f32_2{ position.x, position.y }, elem.tint(i)
            );
        up_count += elevated ? 1.0f : 0.0f;
    }
}

void World::draw_transition(const WorldTransition& t) const {
    using Motion = WorldTransition::Motion;
    if (t.motion == Motion::Move) {
        draw_tile_stack(t.elem, t.position);
        return;
    }
    const float progress = 1.f - float(t.anim_steps_left) / WorldTransition::VERTICAL_STEPS;
    if (t.motion != Motion::Sink) {
        // The lowered gate cap sits ten rows below the raised cap in the 18px atlas.
        const float lowered = t.motion == Motion::Lower ? progress : 1.f - progress;
        const auto tile = t.elem.stacked_tiles[0];
        if (lowered == 1)
            iso.draw_tile(0, tile + 5, t.position);
        else
            iso.draw_lowered(0, tile, t.position, lowered * (10.f / 18.f));
        return;
    }

    // One tier is half a sprite high. Slide the whole stack together, clipping
    // each tier against its own silhouette once it reaches ground level.
    const auto& cell = t.elem;
    usize depth = 0;
    while (depth < cell.stacked_tiles.size() && cell.stacked_tiles[depth] != END)
        ++depth;
    const bool flat = cell.has_floor_overlay();
    const float drop = progress * (flat ? 1.f : (depth + 1) * 0.5f);
    for (usize i = 0; i < depth; ++i) {
        const float offset = drop - (flat ? 0.f : i * 0.5f);
        if (cell.stacked_tiles[i] == SKIP || offset >= 1)
            continue;
        const auto tile = cell.stacked_tiles[i] + cell.anim_step[i];
        if (offset < 0)
            iso.draw_tile(cell.atlas(i), tile, {t.position.x + offset * 2, t.position.y + offset * 2}, cell.tint(i));
        else
            iso.draw_lowered(cell.atlas(i), tile, t.position, offset, cell.tint(i));
    }
}

void World::draw() const {
    // Rebuild + re-upload the static cache only when it is dirty (TODO 3.5):
    // world mutations, animation steps, zoom changes and the first frame. A
    // steady-state frame (no changes) pays none of that.
    cache_.frame_begin(*this, iso, merged_);

    // Visible range.
    const TileRange vrange = iso.visible_range(0);
    const i64 x0 = std::max<i64>(0, vrange.x0);
    const i64 x1 = std::min<i64>(w - 1, vrange.x1);
    const i64 y0 = std::max<i64>(0, vrange.y0);
    const i64 y1 = std::min<i64>(h - 1, vrange.y1);

    if (batch_statics_debug_) {
        // F9: reference path — everything through the raylib batch, exactly
        // like the old tree (static stacks + transitions interleaved per cell).
        for (i64 sum = x0 + y0; sum <= x1 + y1; ++sum)
            for (i64 x = std::max<i64>(x0, sum - y1); x <= std::min<i64>(x1, sum - y0); ++x) {
                const i64 y = sum - x;
                draw_tile_stack(get_ref((usize)x, (usize)y), f32_2{ (f32)x, (f32)y });
                if (!player_transition.empty()
                    and static_cast<i64>(player_transition.position.x + 0.5f) == x
                    and static_cast<i64>(player_transition.position.y + 0.5f) == y)
                    draw_tile_stack(player_transition.elem, player_transition.position);
                for (const WorldTransition& tran : tile_transitions)
                    if (static_cast<i64>(tran.position.x + 0.5f) == x
                        and static_cast<i64>(tran.position.y + 0.5f) == y)
                        draw_transition(tran);
            }
        return;
    }

    // Bucket transitions by their rounded cell (same as before).
    draw_cells.clear();
    if (!player_transition.empty())
        draw_cells.push_back({
            static_cast<usize>(player_transition.position.y + 0.5f) * w
            + static_cast<usize>(player_transition.position.x + 0.5f),
            &player_transition
        });
    for (const WorldTransition& tran : tile_transitions)
        draw_cells.push_back({
            static_cast<usize>(tran.position.y + 0.5f) * w
            + static_cast<usize>(tran.position.x + 0.5f),
            &tran
        });
    for (usize i = 1; i < draw_cells.size(); ++i) {
        const DrawCell key = draw_cells[i];
        usize j = i;
        while (j > 0 and draw_cells[j - 1].idx > key.idx) {
            draw_cells[j] = draw_cells[j - 1];
            --j;
        }
        draw_cells[j] = key;
    }

    // Fast path (TODO 3.6): no active transitions — the entire VBO is the
    // whole static scene. One draw call, no per-cell walk. Off-screen quads
    // are clipped by the GPU for nearly free, so no CPU culling is needed.
    if (draw_cells.empty()) {
        cache_.begin_raw_draw();
        cache_.draw_whole();
        cache_.end_raw_draw();
        return;
    }

    // Interleave static segments and transition draws in painter's order.
    // The VBO is laid out in painter's order, so a run of consecutive static
    // cells is one contiguous vertex span: merge each run into a single draw
    // call (minor off-screen overdraw at the visible-rect fringe is
    // GPU-clipped for free).
    cache_.begin_raw_draw();
    bool in_raw = true;
    int run_off = -1, run_end = 0;
    auto flush_run = [&]() {
        if (run_off >= 0)
            cache_.draw_segment(run_off, run_end - run_off);
        run_off = -1;
    };

    for (i64 sum = x0 + y0; sum <= x1 + y1; ++sum)
        for (i64 x = std::max<i64>(x0, sum - y1); x <= std::min<i64>(x1, sum - y0); ++x) {
            const i64 y = sum - x;
            const usize ci = static_cast<usize>(y) * w + static_cast<usize>(x);

            // Binary search for transitions on this cell.
            usize lo = 0, hi = draw_cells.size();
            while (lo < hi) {
                const usize mid = (lo + hi) / 2;
                if (draw_cells[mid].idx < ci) lo = mid + 1;
                else hi = mid;
            }
            const usize range_begin = lo;
            while (lo < draw_cells.size() and draw_cells[lo].idx == ci) ++lo;
            const usize range_end = lo;

            // Static content of this cell (raw GL). Re-enter the raw path if
            // transitions on an earlier cell ended it. Accumulated into the
            // current run; flushed when a transition cell (or the end) is hit.
            if (cache_.has_cell((usize)x, (usize)y)) {
                if (!in_raw) { cache_.begin_raw_draw(); in_raw = true; }
                CacheCellRec rec = cache_.cell_rec((usize)x, (usize)y);
                if (run_off < 0) run_off = rec.offset;
                run_end = rec.offset + rec.count;
            }

            // Transitions at this cell (batch path) break the static run.
            if (range_begin != range_end) {
                flush_run();
                if (in_raw) { cache_.end_raw_draw(); in_raw = false; }
                for (usize i = range_begin; i < range_end; ++i)
                    draw_transition(*draw_cells[i].t);
            }
        }

    flush_run();
    if (in_raw) cache_.end_raw_draw();
}

usize World::begin_changes() {
    recorded.resize(world.size());
    change_start = changes.size();
    return change_start;
}

void World::set(usize x, usize y, const WorldElement& elem) {
    const usize index = y * w + x;
    if (change_start != USIZEMAX && !recorded[index]) {
        changes.push_back({index, world[index]});
        recorded[index] = true;
    }
    world[index] = elem;
    cache_.dirty();
}

void World::end_changes() {
    // Clear just this move's bits, independent of the size of the level.
    for (usize i = change_start; i < changes.size(); ++i)
        recorded[changes[i].index] = false;
    change_start = USIZEMAX;
}

void World::undo_changes(usize start) {
    // A move may still be animating. Discard its pending writes as well.
    end_changes();
    player_transition.clear();
    tile_transitions.clear();
    player_ticks = 0;
    while (changes.size() > start) {
        const auto& change = changes.back();
        world[change.index] = change.previous;
        changes.pop_back();
    }
    cache_.dirty();
}

void World::step_animations() {
    bool changed = false;
    for (WorldElement& elem : world)
        for (i64 i = 0; i < elem.stacked_tiles.size() and elem.stacked_tiles[i] != END; ++i)
            if (elem.stacked_tiles[i] != SKIP) {
                if (elem.animation_steps[i] == 0)
                    continue;
                elem.anim_step[i] = (elem.anim_step[i] + 1) % elem.animation_steps[i];
                changed = true;
            }
    if (changed)
        cache_.note_anim_step();
}

void World::update_actor_frames() {
    auto& sprite = player_transition.elem;
    const unsigned frames = sprite.animation_steps[0];
    const bool running = sprite.stacked_tiles[0] == El::PLAYER_MOVE_FAST().stacked_tiles[0];
    const unsigned ticks_per_pose = running ? 1 : 2;
    if (frames)
        sprite.anim_step[0] = (player_ticks / ticks_per_pose) % frames;

    // Robots move on the same ticks, but face their own direction when walking.
    for (auto& t : tile_transitions) {
        if (t.motion != WorldTransition::Motion::Move || !t.elem.is_robot())
            continue;
        t.elem.stacked_tiles[0] = El::PLAYER_MOVING(t.increment, running).stacked_tiles[0];
        t.elem.anim_step[0] = sprite.anim_step[0];
    }
}

void World::set_player_running(bool running) {
    if (!is_player_moving()) {
        player_ticks = 0;
        return;
    }
    const auto sprite = El::PLAYER_MOVING(player_transition.increment, running);
    if (player_transition.elem.stacked_tiles[0] != sprite.stacked_tiles[0]) {
        player_transition.elem = sprite;
        update_actor_frames();
    }
}

void World::step_transitions() {
    auto advance = [this](WorldTransition& tran) {
        // Position and duration belong to the whole stack, not individual tiers.
        tran.position.x += tran.increment.x;
        tran.position.y += tran.increment.y;
        if (tran.anim_steps_left > 0)
            --tran.anim_steps_left;
        if (tran.anim_steps_left == 0 && !tran.on_end.empty())
            set(tran.end_x, tran.end_y, tran.on_end);
    };

    for (WorldTransition& tran : tile_transitions) {
        for (usize i = 0; i < tran.elem.stacked_tiles.size() && tran.elem.stacked_tiles[i] != END; ++i) {
            const u8 frames = tran.elem.animation_steps[i];
            if (tran.elem.stacked_tiles[i] == SKIP || !frames)
                continue;
            if (tran.motion == WorldTransition::Motion::Move && tran.elem.is_robot(i))
                continue;
            tran.elem.anim_step[i] = (tran.elem.anim_step[i] + 1) % frames;
        }
        advance(tran);
    }
    tile_transitions.erase(std::remove_if(tile_transitions.begin(), tile_transitions.end(), [](const WorldTransition& tran) {
        return tran.anim_steps_left == 0;
    }), tile_transitions.end());

    if (!player_transition.empty()) {
        ++player_ticks;
        update_actor_frames();
        advance(player_transition);
        if (player_transition.anim_steps_left == 0)
            player_transition.clear();
    }
}

void World::validate_sprites() const {
    for (const auto& cell : world) {
        for (usize j = 0; j < cell.stacked_tiles.size(); ++j) {
            const auto tile = cell.stacked_tiles[j];
            if (tile == WorldElement::END)
                break;
            if (j == cell.stacked_tiles.size() - 1)
                throw std::runtime_error("Unterminated tile stack");
            if (tile == WorldElement::SKIP && !cell.is_robot(j))
                continue;
            if (cell.pickup_at(j) && !cell.is_pickup())
                throw std::runtime_error("Pickups require empty ground or a single shadow");
            if (cell.is_robot(j)) {
                auto base = cell;
                base.pop_end();
                if (tile != 0 || cell.animation_steps[j] != 4 || j + 1 != cell.stack_size() ||
                    (!base.empty() && !base.is_walkable()))
                    throw std::runtime_error("Robot requires empty ground, a shadow or an open gate");
            }
            const auto atlas = cell.atlas(j);
            if (atlas >= iso.atlas_count() || cell.is_player(j) ||
                tile + std::max<int>(1, cell.animation_steps[j]) > iso.atlas_ref(atlas).count())
                throw std::runtime_error("Invalid level sprite or embedded player");
        }
    }
}
