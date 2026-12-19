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
            ++colors[tile - 40].targets;
        } else if (tile >= 45 && tile < 55) {
            gates.push_back({i, tile >= 50});
            ++colors[(tile - 45) % 5].gates;
        }
    }
    if (!targets())
        throw std::runtime_error(info.gem_goal() ? "Gem level has no pickups" : "Box level has no targets");
    update_gates(GateUpdate::Spawn);
    auto spawn = world.get(info.x, info.y);
    if (!spawn.player_can_enter())
        throw std::runtime_error("Player start is blocked");
    player.set(info.x, info.y);
    update_goal();
}

void Puzzle::update_gates(GateUpdate mode) {
    matched = 0;
    for (auto& c : colors)
        c.matched = c.open = 0;
    for (usize index : shadows) {
        const auto& cell = world.data()[index];
        int color = cell.stacked_tiles[0] - 40;
        if (cell.is_walkable_movable_stack() && cell.stacked_tiles[1] == 35 + color) {
            ++colors[color].matched;
            ++matched;
        }
    }
    for (auto [index, initially_open] : gates) {
        const auto& cell = world.data()[index];
        int tile = cell.stacked_tiles[0], color = (tile - 45) % 5;
        auto& circuit = colors[color];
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
            world.move_tile(WorldTransition({float(x), float(y)}, x, y, {0, 0}, El(0, 45 + color), end,
                                            WorldTransition::GATE_STEPS));
        }
    }
}

// Called only after spawning or settling a move.
void Puzzle::update_goal() {
    const auto x = player.get_x(), y = player.get_y();
    auto cell = world.get(x, y);
    const usize layer = cell.pickup_layer();
    if (int kind = cell.gem_kind(layer); kind >= 0) {
        ++gems[kind].collected;
        ++pickups.collected;
        cell.erase_layer(layer);
        world.set(x, y, cell);
    }
    solved = progress() == targets() && !world.is_tile_moving();
}

void Puzzle::advance(double dt, double tick_duration, bool running) {
    if (solved || expired)
        return;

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

void Puzzle::input(bool running) {
    if (!world.is_tile_moving() && !world.is_player_moving() && !solved && !expired) {
        const usize start = world.begin_changes();
        const usize x = player.get_x(), y = player.get_y();
        player.step(running);
        if (world.is_player_moving()) {
            UndoEntry entry{start, x, y, {}};
            for (usize i = 0; i < gems.size(); ++i)
                entry.collected[i] = gems[i].collected;
            history.push_back(entry);
            ++moves;
        } else {
            world.end_changes();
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
    --moves;
    history.pop_back();
}
