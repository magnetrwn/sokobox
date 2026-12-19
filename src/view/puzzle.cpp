#include "puzzle.hpp"
#include "serializer.hpp"

Puzzle::Puzzle(const LevelInfo& level, IsometricView& iso, MergedTexture& merged, const World* preview)
    : info(level), world(preview ? preview->width() : 0, preview ? preview->height() : 0, iso, merged),
      player(world) {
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
    if (solved || expired)
        return;

    // Poll edges once per frame, even when sprinting advances several ticks.
    select_item();
    input(running);
    transition_time += dt * (running ? 2 : 1);
    while (transition_time >= tick_duration && (world.is_player_moving() || world.is_tile_moving())) {
        transition_time -= tick_duration;
        tick();
        // Resolve gates and completion before starting the next held move.
        // Never render the temporary idle tile between consecutive moves.
        input(running);
    }
    if (!world.is_player_moving() && !world.is_tile_moving())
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
    if (!world.is_tile_moving() && !world.is_player_moving() && !solved && !expired) {
        if (pending_item >= 0) {
            use_item(static_cast<Item>(pending_item));
            pending_item = -1;
        } else if (!ctrl_held && !wait_for_release) {
            const usize start = world.begin_changes();
            const usize x = player.get_x(), y = player.get_y();
            player.step(running);
            if (world.is_player_moving()) {
                record_action(start, x, y);
                ++moves;
            } else {
                world.end_changes();
            }
        }
    }
    world.set_player_running(running);
}

void Puzzle::tick() {
    bool moving = world.is_player_moving() || world.is_tile_moving();
    world.step_transitions();
    if (moving && !world.is_player_moving() && !world.is_tile_moving()) {
        update_gates(GateUpdate::Move);
        update_goal();
        if (!world.is_tile_moving())
            world.end_changes();
    }
}

void Puzzle::undo() {
    if (!can_undo())
        return;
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
    history.pop_back();
}
