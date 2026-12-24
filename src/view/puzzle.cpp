#include "puzzle.hpp"
#include "serializer.hpp"

Puzzle::Puzzle(const LevelInfo& level, IsometricView& iso, MergedTexture& merged, const World* preview,
               Replay recording)
    : replay(std::move(recording)), playback(!replay.events.empty()), info(level),
      world(preview ? preview->width() : 0, preview ? preview->height() : 0, iso, merged),
      player(world, replay.info.steps) {
    if (!info.playable())
        throw std::runtime_error("Unsupported level");
    if (preview)
        std::copy_n(preview->data(), preview->size(), world.data());
    else
        WorldSerializer::load(info.path, world);
    if (world.width() != info.width || world.height() != info.height ||
        world.size() != info.width * info.height || world.is_oob(info.x, info.y))
        throw std::runtime_error("Board dimensions disagree with levelset.ini");
    world.validate_sprites();
    const auto fingerprint = Replay::fingerprint(info, world);
    if (playback) {
        if (replay.info.fingerprint != fingerprint)
            throw std::runtime_error("Replay needs the original level.");
        if (info.timeout && replay.info.duration > u64(info.timeout) * 1000000)
            throw std::runtime_error("Replay exceeds the level time limit.");
    } else {
        replay.info.fingerprint = fingerprint;
        replay.info.steps = player.steps();
        replay.info.level = info.name;
        replay.info.id = info.id;
        replay.info.tickUs = std::lround(util::cfg_f32("Settings.Timing", "LOOP_TRANSITION_STEP_TRIG") * 1e6);
    }
    for (usize i = 0; i < world.size(); ++i) {
        auto& cell = world.data()[i];
        cell.randomize_item_frames();
        if (int kind = cell.gem_kind(cell.pickup_layer()); kind >= 0) {
            ++gems[kind].total;
            ++pickups.total;
        }
        if (cell.tileset[0] != 0)
            continue;
        int tile = cell.stacked_tiles[0];
        if (tile >= 40 && tile < 55 && cell.stacked_tiles[1] != WorldElement::END &&
            !cell.has_floor_overlay())
            throw std::runtime_error("Invalid stack on a shadow or gate");
        if (cell.has_shadow()) {
            shadows.push_back(i);
        } else if (tile >= 45 && tile < 55) {
            gates.push_back({i, tile >= 50});
        }
    }
    update_gates(GateUpdate::Spawn);
    if (!targets())
        throw std::runtime_error(info.gem_goal() ? "Gem level has no pickups" : "Box level has no targets");
    auto spawn = world.get(info.x, info.y);
    if (!spawn.player_can_enter())
        throw std::runtime_error("Player start is blocked");
    player.set(info.x, info.y);
    update_goal();
}

void Puzzle::update_gates(GateUpdate mode) {
    matched = 0;
    // Nitro can remove an authored circuit tile. Undo can bring it back.
    colors = {};
    shadow_count = 0;
    for (usize index : shadows) {
        const auto& cell = world.data()[index];
        if (!cell.has_shadow())
            continue;
        int color = cell.stacked_tiles[0] - 40;
        ++shadow_count;
        ++colors[color].targets;
        if (cell.is_walkable_movable_stack() && cell.stacked_tiles[1] == 35 + color) {
            ++colors[color].matched;
            ++matched;
        }
    }
    for (auto [index, initially_open] : gates) {
        const auto& cell = world.data()[index];
        int tile = cell.stacked_tiles[0];
        if (cell.tileset[0] != 0 || tile < 45 || tile >= 55)
            continue;
        int color = (tile - 45) % 5;
        auto& circuit = colors[color];
        ++circuit.gates;
        // The restored stacks already contain the exact gate states, including
        // gates held open by an occupant. Only recount them for the HUD.
        if (mode == GateUpdate::Restore) {
            if (tile >= 50)
                ++circuit.open;
            continue;
        }
        // Derive the desired state from the level on every check, even after a delayed close.
        // On load the player hasn't been added to the stack yet.
        const bool occupied = cell.stacked_tiles[1] != WorldElement::END ||
                              (mode == GateUpdate::Spawn && initially_open && index == info.y * info.width + info.x);
        const bool open = occupied || (initially_open != circuit.active());
        if (open)
            ++circuit.open;
        if (open == (tile >= 50))
            continue;
        usize x = index % info.width, y = index / info.width;
        WorldElement end = El(0, (open ? 50 : 45) + color);
        if (mode == GateUpdate::Spawn)
            world.set(x, y, end);
        else {
            world.unset(x, y);
            using Motion = WorldTransition::Motion;
            world.move_tile(WorldTransition::vertical(x, y, open ? Motion::Lower : Motion::Raise,
                                                      El(0, 45 + color), end));
        }
    }
}

// Called only after spawning or settling a move.
void Puzzle::update_goal() {
    const auto x = player.get_x(), y = player.get_y();
    auto cell = world.get(x, y);
    const usize layer = cell.pickup_layer();
    if (cell.pickup_at(layer)) {
        if (int kind = cell.gem_kind(layer); kind >= 0) {
            ++gems[kind].collected;
            ++pickups.collected;
        } else {
            ++items[cell.item_kind(layer)];
            if (ctrl_held && selection == no_selection && pending_item < 0)
                selection = next_item(items, no_selection, 1);
        }
        cell.erase_layer(layer);
        world.set(x, y, cell);
    }
    solved = progress() == targets() && !world.is_tile_moving();
}

void Puzzle::advance(double dt, double tick_duration, bool running) {
    if (finished()) return;
    if (playback) {
        play(dt);
        return;
    }
    if (info.timeout && elapsed + dt >= info.timeout) {
        elapsed = info.timeout;
        expired = true;
        return;
    }
    replay.info.tickUs = std::lround(tick_duration * 1e6);
    if (running != sprint) {
        sprint = running;
        log_event(sprint ? Action::Sprint : Action::Walk);
    }
    // Poll edges once per frame, even when sprinting advances several ticks.
    input(running);
    elapsed += dt;
    transition_time += dt * (running ? 2 : 1);
    while (transition_time >= tick_duration && busy()) {
        transition_time -= tick_duration;
        tick();
        // Resolve gates and completion before starting the next held move.
        // Never render the temporary idle tile between consecutive moves.
        apply_input(running);
    }
    if (!busy())
        transition_time = 0;
}

void Puzzle::select_item() {
    const bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    const bool direction_down = IsKeyDown(KEY_A) || IsKeyDown(KEY_D);
    if (!direction_down)
        wait_for_release = false;
    if (ctrl && pending_item < 0) {
        if (!ctrl_held)
            selection = next_item(items, no_selection, 1);
        const int step = int(IsKeyPressed(KEY_D)) - int(IsKeyPressed(KEY_A));
        if (step && selection != no_selection)
            selection = next_item(items, selection, step);
        wait_for_release = direction_down;
    } else if (ctrl_held && !ctrl) {
        if (selection >= 0)
            pending_item = selection;
        selection = no_selection;
    }
    ctrl_held = ctrl;
}

void Puzzle::record_action(usize start, usize x, usize y) {
    UndoEntry entry{start, x, y, moves, items, {}};
    for (usize i = 0; i < gems.size(); ++i)
        entry.collected[i] = gems[i].collected;
    history.push_back(entry);
}

void Puzzle::use_item(Item item) {
    const usize x = player.get_x(), y = player.get_y();
    log_event(Action::Nitro);
    record_action(world.begin_changes(), x, y);
    --items[static_cast<usize>(item)];
    if (item == Item::Nitro)
        use_nitro(x, y);
    if (!world.is_tile_moving())
        world.end_changes();
}

void Puzzle::use_nitro(usize x, usize y) {
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const usize tx = x + dx, ty = y + dy;
            if ((!dx && !dy) || world.is_oob(tx, ty))
                continue;
            const auto cell = world.get(tx, ty);
            if (cell.empty() || cell.is_pickup() || (cell.has_shadow() && cell.is_walkable()))
                continue;
            world.unset(tx, ty);
            world.move_tile(WorldTransition::vertical(tx, ty, WorldTransition::Motion::Sink, cell));
        }
    }
}

void Puzzle::input(bool running) {
    select_item();
    // Buffer one tap during a transition. A later tap replaces it, so movement
    // cannot build up a long queue while a gate is changing state.
    if (ctrl_held || wait_for_release || pending_item >= 0)
        pending_direction = -1;
    else if (stepMode == StepMode::Single) {
        const auto* keys = movement_keys(player.layout);
        for (int i = 0; i < 4; ++i) {
            if (IsKeyPressed(keys[i])) {
                pending_direction = i;
                break;
            }
        }
    }
    apply_input(running);
}

void Puzzle::apply_input(bool running) {
    if (!busy() && !solved && !expired) {
        if (pending_item >= 0) {
            use_item(static_cast<Item>(pending_item));
            pending_item = -1;
        } else if (!ctrl_held && !wait_for_release) {
            if (stepMode == StepMode::Free)
                begin_move(running);
            else if (pending_direction >= 0) {
                begin_move(running, pending_direction);
                pending_direction = -1;
            }
        }
    }
    world.set_player_running(running);
}

bool Puzzle::begin_move(bool running, int direction) {
    const usize start = world.begin_changes();
    const usize x = player.get_x(), y = player.get_y();
    const int accepted = player.step(running, direction);
    if (accepted < 0) {
        world.end_changes();
        return false;
    }
    log_event(static_cast<Action>(accepted));
    record_action(start, x, y);
    ++moves;
    return true;
}

void Puzzle::tick() {
    const bool moving = busy();
    if (moving) ++ticks;
    world.step_transitions();
    if (moving && !busy()) {
        update_gates(GateUpdate::Move);
        update_goal();
        if (!world.is_tile_moving())
            world.end_changes();
    }
}

void Puzzle::undo() {
    if (!can_undo())
        return;
    log_event(Action::Undo);
    const auto& entry = history.back();
    world.undo_changes(entry.change_start);
    player.restore_position(entry.x, entry.y);
    pickups.collected = 0;
    for (usize i = 0; i < gems.size(); ++i) {
        gems[i].collected = entry.collected[i];
        pickups.collected += gems[i].collected;
    }
    update_gates(GateUpdate::Restore);
    transition_time = 0;
    solved = false;
    moves = entry.moves;
    items = entry.items;
    selection = no_selection;
    pending_item = -1;
    pending_direction = -1;
    history.pop_back();
}

void Puzzle::log_event(Action action) {
    if (playback) return;
    replay.events.push_back({u64(std::llround(elapsed * 1e6)), ticks, action});
    ticks = 0;
}

Replay Puzzle::completed_replay(const std::string& set) const {
    if (!solved || playback)
        throw std::runtime_error("Complete the level to save a replay.");
    auto result = replay;
    result.info.set = set;
    result.info.duration = std::llround(elapsed * 1e6);
    result.info.moves = moves;
    result.events.push_back({result.info.duration, ticks, Action::Finish});
    return result;
}

void Puzzle::play(double dt) {
    const double target = std::min(elapsed + dt, replay.info.duration / 1e6);
    auto check = [](bool ok) {
        if (!ok) throw std::runtime_error("Replay diverged from the recorded run.");
    };
    while (cursor < replay.events.size()) {
        const auto& event = replay.events[cursor];
        const double at = event.us / 1e6;
        const double until = std::min(at, target);
        transition_time += (until - elapsed) * (sprint ? 2 : 1);
        elapsed = until;
        // Interpolate between actions, snapping to the recorded tick boundary
        // before applying one. Undo can interrupt a push or gate mid-animation.
        while (ticks < event.ticks && (until == at || transition_time >= tick_seconds())) {
            check(busy());
            transition_time = std::max(0., transition_time - tick_seconds());
            tick();
        }
        if (!busy()) transition_time = 0;
        if (until < at) break;
        ticks = 0;
        switch (event.action) {
        case Action::NE: case Action::SE: case Action::NW: case Action::SW:
            check(!solved && !busy() && begin_move(sprint, int(event.action)));
            break;
        case Action::Sprint: case Action::Walk:
            sprint = event.action == Action::Sprint;
            world.set_player_running(sprint);
            break;
        case Action::Nitro:
            check(!solved && !busy() && items[usize(Item::Nitro)]);
            use_item(Item::Nitro);
            break;
        case Action::Undo:
            check(can_undo());
            undo();
            break;
        case Action::Finish:
            check(solved && !busy() && moves == replay.info.moves);
            break;
        }
        ++cursor;
    }
}
