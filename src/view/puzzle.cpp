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
        const auto& cell = world.data()[i];
        if (int kind = cell.gem_kind(); kind >= 0) {
            if (!cell.is_pickup())
                throw std::runtime_error("Invalid stack on a pickup");
            ++gems[kind].total;
            ++pickups.total;
        }
        if (cell.tileset[0] != 0)
            continue;
        int tile = cell.stacked_tiles[0];
        if (tile >= 40 && tile < 55 && cell.stacked_tiles[1] != WorldElement::END &&
            !cell.is_walkable_movable_stack())
            throw std::runtime_error("Invalid stack on a shadow or gate");
        if (tile >= 40 && tile < 45) {
            shadows.push_back(i);
            ++colors[tile - 40].targets;
        } else if (tile >= 45 && tile < 55) {
            gates.push_back({i, tile >= 50});
            ++colors[(tile - 45) % 5].gates;
        }
    }
    if (!targets())
        throw std::runtime_error(info.gem_goal() ? "Gem level has no pickups" : "Box level has no targets");
    update_gates(false);
    auto spawn = world.get(info.x, info.y);
    if (!spawn.player_can_enter())
        throw std::runtime_error("Player start is blocked");
    player.set(info.x, info.y);
    update_goal();
}

void Puzzle::update_gates(bool animate) {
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
        // Derive the desired state from the level on every check, even after a delayed close.
        // On load the player hasn't been added to the stack yet.
        const bool occupied = cell.stacked_tiles[1] != WorldElement::END ||
                              (!animate && initially_open && index == info.y * info.width + info.x);
        const bool open = occupied || (initially_open != circuit.active());
        if (open)
            ++circuit.open;
        if (open == (tile >= 50))
            continue;
        usize x = index % info.width, y = index / info.width;
        WorldElement end = El(0, (open ? 50 : 45) + color);
        if (!animate)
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
    if (int kind = cell.gem_kind(); kind >= 0) {
        ++gems[kind].collected;
        ++pickups.collected;
        cell.pop_front();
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
        player.step(running);
        if (world.is_player_moving())
            ++moves;
    }
    world.set_player_running(running);
}

void Puzzle::tick() {
    bool moving = world.is_player_moving() || world.is_tile_moving();
    world.step_transitions();
    if (moving && !world.is_player_moving() && !world.is_tile_moving()) {
        update_gates(true);
        update_goal();
    }
}
