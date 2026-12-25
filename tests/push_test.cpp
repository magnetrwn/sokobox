// Run from static/ with a display or xvfb-run. Link with -Wl,--wrap=IsKeyDown,--wrap=IsKeyPressed.
#include "editor.hpp"
#include "checkerfloor.hpp"
#include "zoom.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

static int direction = KEY_S;
static bool control = false;
static int pressed = KEY_NULL;
extern "C" bool __wrap_IsKeyPressed(int key) {
    return key == pressed;
}
extern "C" bool __wrap_IsKeyDown(int key) {
    return key == direction || (control && key == KEY_RIGHT_CONTROL);
}

static void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

static Image render(World& world, RenderTexture2D target) {
    BeginTextureMode(target);
    ClearBackground(BLACK);
    world.draw();
    EndTextureMode();
    return LoadImageFromTexture(target.texture);
}

static void compare(World& world, RenderTexture2D target) {
    Image cached = render(world, target);
    world.toggle_batch_statics();
    Image reference = render(world, target);
    world.toggle_batch_statics();
    check(cached.data && reference.data &&
              std::memcmp(cached.data, reference.data, cached.width * cached.height * 4) == 0,
          "Cached frame differs from reference renderer");
    UnloadImage(reference);
    UnloadImage(cached);
}

static void tap(Puzzle& game, bool running = false) {
    pressed = direction;
    game.input(running);
    pressed = KEY_NULL;
}

static void move(Puzzle& game, int key) {
    direction = key;
    tap(game);
    check(game.world.is_player_moving(), "Unexpected blocked move");
    for (int i = 0; i < 270 && (game.world.is_player_moving() || game.world.is_tile_moving()); ++i)
        game.tick();
    check(!game.world.is_player_moving() && !game.world.is_tile_moving(), "Unfinished move");
}

static void test_levels(IsometricView& iso, MergedTexture& merged) {
    const auto tutorial = LevelSet::read("levels/00_tutorial");
    check(tutorial.levels.size() == 12 && tutorial.levels.back().name == "Switchyard",
          "Missing Tutorial finale");
    for (const auto& level : tutorial.levels) {
        Puzzle puzzle(level, iso, merged);
        check(level.playable() && puzzle.targets(), "Unplayable Tutorial level");
    }

    const auto set = LevelSet::read("../tests/fixtures/levels/mechanics");
    check(set.levels.size() == 4 && set.levels[1].timeout == 120, "Missing mechanics fixtures");
    Puzzle first(set.levels[0], iso, merged);
    check(first.world.get(4, 3).stacked_tiles[0] == 45, "Red gate should start raised");
    move(first, KEY_S);
    check(first.matched == 1 && first.world.get(4, 3).is_walkable(), "Gate did not lower");
    for (int key : {KEY_W, KEY_D, KEY_D, KEY_D, KEY_W, KEY_D, KEY_S})
        move(first, key);
    check(first.solved && first.moves == 8, "First level failed");

    first.undo();
    check(!first.solved && first.moves == 7 && first.matched == 1, "Undo did not reopen level");
    move(first, KEY_S);
    check(first.solved, "Could not complete the level again after undo");

    Puzzle retry(set.levels[0], iso, merged);
    for (int key : {KEY_S, KEY_A, KEY_S, KEY_D})
        move(retry, key);
    check(!retry.matched && retry.world.get(4, 3).stacked_tiles[0] == 45, "Gate did not rise");

    Puzzle second(set.levels[1], iso, merged);
    move(second, KEY_S);
    move(second, KEY_S);
    check(second.matched == 1 && !second.colors[1].open, "Partial match opened gate");
    for (int key : {KEY_W, KEY_W, KEY_D, KEY_D, KEY_S, KEY_S})
        move(second, key);
    check(second.colors[1].open == 1, "Double lock did not open");
    for (int key : {KEY_W, KEY_D, KEY_D, KEY_D, KEY_S, KEY_D})
        move(second, key);
    check(second.solved && second.matched == 3, "Second level failed");

    LevelInfo bad = set.levels[0];
    bad.width++;
    bool rejected = false;
    try {
        Puzzle invalid(bad, iso, merged);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    check(rejected, "Mismatched dimensions accepted");
    direction = KEY_S;
}

static void test_replays(IsometricView& iso, MergedTexture& merged, const std::string& root) {
    auto set = LevelSet::read("../tests/fixtures/levels/mechanics");
    auto level = set.levels[0];
    Puzzle game(level, iso, merged);
    game.stepMode = StepMode::Single;
    constexpr double tick = .0375;
    auto frame = [&](int key, double dt, bool sprint = false) {
        direction = pressed = key;
        game.advance(dt, tick, sprint);
        pressed = KEY_NULL;
    };
    frame(KEY_NULL, .5);
    frame(KEY_S, tick * 2);
    frame(KEY_NULL, tick * 1.5, true); // Undo during the opening gate.
    game.undo();
    frame(KEY_S, .01, true);
    frame(KEY_NULL, .4);
    for (int key : {KEY_W, KEY_D, KEY_D, KEY_D, KEY_W, KEY_D, KEY_S}) {
        frame(key, .015);
        frame(KEY_NULL, .4, key == KEY_W);
    }
    check(game.solved && game.moves == 8, "Recording did not complete");
    game.undo();
    frame(KEY_S, .02);
    frame(KEY_NULL, .3);
    const auto recording = game.completed_replay(set.name);
    const auto folder = root + "-replays";
    const auto file = recording.save(folder);
    check(recording.save(folder) != file, "Replay overwrote another save");
    ReplayLibrary library;
    library.scan(folder);
    check(library.entries.size() == 2 && library.entries[0].info.moves == 8, "Missing replay metadata");
    for (double dt : {1./144, 1./30, .67, 10.}) {
        Puzzle watch(level, iso, merged, nullptr, Replay::read(file));
        watch.player.layout = MovementLayout::WQAS;
        direction = KEY_A;
        for (int i = 0; i < 2000 && !watch.finished(); ++i)
            watch.advance(dt, .09, true);
        check(watch.finished() && watch.solved && watch.moves == game.moves &&
                  watch.player.get_x() == game.player.get_x() && watch.matched == game.matched &&
                  std::abs(watch.elapsed - game.elapsed) < .000001, "Playback drifted");
    }
    ++level.timeout;
    bool rejected = false;
    try { Puzzle mismatch(level, iso, merged, nullptr, recording); }
    catch (const std::exception&) { rejected = true; }
    check(rejected, "Changed level rules accepted");
    auto divergent = recording;
    ++divergent.info.moves;
    rejected = false;
    try {
        Puzzle watch(set.levels[0], iso, merged, nullptr, std::move(divergent));
        watch.advance(10, tick, false);
    } catch (const std::exception&) { rejected = true; }
    check(rejected, "Divergent replay reported success");
    std::ofstream(file, std::ios::app | std::ios::binary).put('x');
    rejected = false;
    try { Replay::read(file); } catch (const std::exception&) { rejected = true; }
    check(rejected, "Damaged replay accepted");

    Editor editor(iso, merged);
    editor.level().type = "gem";
    editor.paint(4, 3, first_item_brush);
    editor.paint(5, 3, 1);
    editor.paint(6, 3, first_gem_brush);
    Puzzle nitro(editor.level(), iso, merged, &editor.board());
    direction = KEY_NULL;
    for (int i = 0; i < 2; ++i) {
        control = true;
        nitro.advance(.05, tick, false);
        control = false;
        nitro.advance(.04, tick, false);
        if (!i) nitro.undo();
    }
    nitro.advance(.3, tick, false);
    direction = KEY_D;
    nitro.advance(.5, tick, true);
    Puzzle watch(editor.level(), iso, merged, &editor.board(), nitro.completed_replay("Test"));
    watch.advance(5., tick, false);
    check(watch.finished() && watch.solved && !watch.items[0] && watch.moves == 2, "Nitro replay failed");
    direction = KEY_S;
}

static void test_movement_layouts(IsometricView& iso, MergedTexture& merged) {
    Editor editor(iso, merged);
    editor.paint(0, 0, 40);
    Puzzle game(editor.level(), iso, merged, &editor.board());
    auto step = [&](int key, usize x, usize y) {
        move(game, key);
        check(game.player.get_x() == x && game.player.get_y() == y, "Incorrect movement layout");
    };
    direction = KEY_Q;
    tap(game);
    check(!game.moves, "Q moved the player under default WASD");
    step(KEY_A, 3, 3);
    step(KEY_W, 3, 2);
    step(KEY_D, 4, 2);
    step(KEY_S, 4, 3);

    game.player.layout = MovementLayout::WQAS;
    direction = KEY_D;
    tap(game);
    check(game.moves == 4, "D moved the player under WQAS");
    step(KEY_Q, 3, 3);
    step(KEY_W, 3, 2);
    step(KEY_S, 4, 2);
    step(KEY_A, 4, 3);
    direction = KEY_S;
}

static void test_items(IsometricView& iso, MergedTexture& merged) {
    const std::array<usize, 5> counts{0, 3, 0, 1, 2};
    check(next_item(counts, no_selection, 1) == 1 && next_item(counts, 1, 1) == 3 &&
              next_item(counts, 4, 1) == cancel_item && next_item(counts, 1, -1) == cancel_item &&
              next_item(counts, cancel_item, 1) == 1 && next_item(counts, cancel_item, -1) == 4 &&
              next_item(counts, 3, -1) == 1 && next_item(Inventory{}, no_selection, 1) == no_selection,
          "Item selection skipped or wrapped incorrectly");

    Editor editor(iso, merged);
    editor.level().type = "gem";
    editor.paint(4, 3, first_item_brush);
    editor.paint(5, 3, 40);
    check(editor.stack(5, 3, first_item_brush), "Cannot place Nitro over a shadow");
    const auto flask = editor.board().get(5, 3);
    check(flask.tileset[1] == 1 && flask.stacked_tiles[1] == 80 && flask.animation_steps[1] == 8,
          "Wrong potion row or animation length");
    editor.paint(6, 3, 45);
    editor.paint(5, 2, 40);
    editor.paint(5, 2, 35);
    editor.paint(4, 2, 1);
    check(editor.stack(4, 2, 2), "Failed to make stacked wall");
    editor.paint(6, 4, first_gem_brush);
    editor.paint(6, 2, first_item_brush);
    Puzzle game(editor.level(), iso, merged, &editor.board());
    check(game.items[0] == 1 && game.targets() == 1 && !game.progress(), "Potion scored as a gem");
    move(game, KEY_D);
    check(game.items[0] == 2 && game.world.get(5, 3).has_shadow() && game.matched == 1,
          "Nitro triggered on pickup");
    control = true;
    direction = pressed = KEY_A;
    game.advance(0, .04, false);
    check(game.selected_item() == cancel_item, "Ctrl+A did not select cancel");
    control = false;
    pressed = KEY_NULL;
    game.advance(.4, .04, false);
    check(game.selected_item() == no_selection && game.moves == 1 && game.items[0] == 2 &&
              !game.world.is_tile_moving() && game.world.get(6, 3).stacked_tiles[0] == 45,
          "Cancel moved the player or deployed Nitro");
    control = true;
    direction = KEY_NULL;
    game.advance(0, .04, false);
    check(game.selected_item() == 0, "Opening the selector did not reset to the first item");
    control = false;
    pressed = KEY_NULL;
    game.advance(.04, .04, false);
    check(game.selected_item() < 0 && game.items[0] == 1 && game.world.is_tile_moving(),
          "Releasing Ctrl failed to deploy Nitro");
    game.undo();
    check(game.items[0] == 2 && !game.world.is_tile_moving() && game.moves == 1 &&
              game.world.get(4, 2).stacked_tiles[1] == 2, "Undo during Nitro lost a stack");
    control = true;
    direction = pressed = KEY_D;
    game.advance(0, .04, false);
    check(game.selected_item() == cancel_item, "Forward wrap skipped cancel");
    direction = pressed = KEY_NULL;
    game.advance(0, .04, false);
    direction = pressed = KEY_D;
    game.advance(0, .04, false);
    check(game.selected_item() == 0, "Could not cycle back from cancel");
    control = false;
    pressed = KEY_NULL;
    game.advance(.4, .04, false);
    check(game.world.get(4, 2).empty() && game.world.get(5, 2).empty() && game.world.get(6, 3).empty() &&
              game.world.get(6, 4).is_pickup() && game.world.get(6, 2).is_pickup() &&
              game.colors[0].targets == 1 && !game.colors[0].gates && game.moves == 1 && !game.matched,
          "Nitro left debris, destroyed pickups or moved the player");
    game.undo();
    check(game.items[0] == 2 && game.colors[0].gates == 1 && game.matched == 1,
          "Undo did not restore Nitro and circuit");
    game.undo();
    check(game.items[0] == 1 && game.world.get(5, 3).is_pickup(), "Undo failed to restore potion pickup");

    Editor corner(iso, merged);
    corner.paint(0, 0, 55);
    corner.paint(0, 0, first_item_brush);
    corner.paint(1, 1, 1);
    corner.paint(3, 3, 40);
    Puzzle edge(corner.level(), iso, merged, &corner.board());
    direction = pressed = KEY_NULL;
    control = true;
    edge.advance(0, .04, false);
    control = false;
    edge.advance(.4, .04, false);
    check(!edge.items[0] && edge.world.get(1, 1).empty() && !edge.moves, "Corner Nitro failed");
    edge.undo();
    check(edge.items[0] && !edge.moves && !edge.can_undo(), "Spawn Nitro undo underflowed");
    direction = pressed = KEY_D;
    edge.advance(0, .04, false);
    direction = pressed = KEY_NULL;
    control = true;
    edge.advance(0, .04, false);
    control = false;
    edge.advance(0, .04, false);
    check(edge.world.is_player_moving() && edge.items[0], "Nitro interrupted an active move");
    edge.advance(.5, .04, false);
    check(!edge.items[0] && edge.world.get(1, 1).empty(), "Queued Nitro failed");
    edge.undo();
    check(edge.items[0] && edge.moves == 1 && edge.player.get_x() == 1, "Queued Nitro merged into move");
    direction = KEY_S;
}

static void test_gems(IsometricView& iso, MergedTexture& merged) {
    auto set = LevelSet::read("../tests/fixtures/levels/mechanics");
    const auto intermediate = LevelSet::read("levels/01_intermediate");
    SetRandomSeed(42);
    Puzzle lockpicking(intermediate.levels.at(1), iso, merged);
    check(lockpicking.info.timeout == 480 && !lockpicking.info.hint.empty(),
          "Missing Lockpicking timer or hint");
    check(lockpicking.info.gem_goal() && lockpicking.targets() == 14 &&
              lockpicking.gems[0].total == 14,
          "Missing Lockpicking coins");

    std::array<bool, Pickup::frames> phases{};
    for (usize i = 0; i < lockpicking.world.size(); ++i) {
        const auto& cell = lockpicking.world.data()[i];
        if (cell.is_pickup()) {
            const usize layer = cell.pickup_layer();
            check(cell.anim_step[layer] < cell.animation_steps[layer], "Invalid starting frame");
            phases[cell.anim_step[layer]] = true;
        }
    }
    check(std::count(phases.begin(), phases.end(), true) > 1, "All coins started in sync");

    // A shorter animation above a shadow must use its own frame count.
    WorldElement item = El(0, 40);
    item.push_end(El(Pickup::atlas, 0, 3));
    for (int i = 0; i < 32; ++i) {
        item.randomize_item_frames();
        check(item.anim_step[0] == 0 && item.anim_step[1] < 3, "Wrong frame range on a stack");
    }

    Puzzle trail(set.levels[2], iso, merged);
    check(trail.info.gem_goal() && trail.targets() == 6 && !trail.progress(), "Missing trail pickups");
    const auto start = trail.world.data();
    const std::vector<WorldElement> initial(start, start + trail.world.size());
    for (int frame = 0; frame < Pickup::frames; ++frame) {
        trail.world.step_animations();
        auto check_sprite = [&](int x, int y, int first) {
            const auto& cell = trail.world.get_ref(x, y);
            const int phase = initial[y * trail.world.width() + x].anim_step[0];
            check(cell.tileset[0] == 1 && cell.stacked_tiles[0] == first &&
                      cell.animation_steps[0] == 8 && cell.anim_step[0] == (phase + frame + 1) % 8,
                  "Incorrect pickup atlas, row or animation");
        };
        check_sprite(2, 1, 0);
        check_sprite(4, 1, 48);
        check_sprite(7, 4, 56);
        check_sprite(1, 5, 64);
    }
    const auto coinFrame = trail.world.get(2, 1).anim_step[0];
    direction = KEY_D;
    tap(trail);
    check(trail.world.get(2, 1).is_pickup() && !trail.progress(), "Pickup disappeared before arrival");
    for (usize i = 0; i < util::cfg_usize("Settings.Timing", "ACTION_STEPS"); ++i)
        trail.tick();
    check(trail.progress() == 1 && trail.world.get(2, 1).is_player(), "Player did not take coin");
    trail.world.step_animations();
    const auto blueFrame = trail.world.get(4, 1).anim_step[0];
    trail.undo();
    check(trail.world.get(2, 1).anim_step[0] == coinFrame &&
              trail.world.get(4, 1).anim_step[0] == blueFrame, "Undo changed item animation phases");
    move(trail, KEY_D);
    move(trail, KEY_A);
    for (int i = 0; i < 6; ++i)
        move(trail, KEY_D);
    check(trail.progress() == 2 && trail.world.get(2, 1).empty(), "Collected coin counted twice");
    for (int i = 0; i < 4; ++i)
        move(trail, KEY_S);
    for (int i = 0; i < 6; ++i)
        move(trail, KEY_A);
    check(trail.solved && trail.gems[0].collected == 3 && trail.gems[1].collected == 1 &&
              trail.gems[2].collected == 1 && trail.gems[3].collected == 1, "Trail totals incorrect");

    trail.undo();
    check(!trail.solved && trail.progress() == 5 && trail.gems[3].collected == 0 &&
              trail.world.get(1, 5).is_pickup(), "Undo lost the last star");
    move(trail, KEY_A);
    check(trail.solved, "Could not collect the restored star");

    Puzzle vault(set.levels[3], iso, merged);
    move(vault, KEY_S);
    move(vault, KEY_S);
    check(!vault.solved && !vault.progress() && vault.colors[0].open, "Gate counted as a pickup");
    tap(vault); // The coin prevents pushing the crate off its shadow.
    check(!vault.world.is_player_moving() && vault.moves == 2 && vault.world.get(2, 5).is_pickup(),
          "Crate entered a pickup cell");
    for (int key : {KEY_A, KEY_S, KEY_S, KEY_D, KEY_D, KEY_W, KEY_W, KEY_D, KEY_D,
                    KEY_S, KEY_S, KEY_W, KEY_W, KEY_W, KEY_W, KEY_D, KEY_D, KEY_S, KEY_S})
        move(vault, key);
    check(vault.solved && vault.progress() == 5, "Vault did not finish on the star");

    Editor editor(iso, merged);
    editor.level().type = "gem";
    editor.paint(0, 0, 40);
    bool rejected = false;
    try {
        Puzzle missing(editor.level(), iso, merged, &editor.board());
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    check(rejected, "Shadow alone enabled a gem level");
    editor.paint(5, 3, first_gem_brush + 3);
    check(!editor.stack(5, 3, 35), "Crate stacked on pickup");
    Puzzle preview(editor.level(), iso, merged, &editor.board());
    move(preview, KEY_D);
    check(preview.solved && !preview.matched && editor.board().get(5, 3).is_pickup(),
          "Unmatched shadow blocked completion or pickup lost from editor");

    // A pickup blocks a crate only until the player reaches it via another path.
    editor.paint(5, 3, 35);
    editor.paint(6, 3, first_gem_brush + 1);
    editor.paint(8, 2, first_gem_brush + 2);
    Puzzle blocked(editor.level(), iso, merged, &editor.board());
    direction = KEY_D;
    tap(blocked);
    check(!blocked.moves && blocked.world.get(6, 3).is_pickup(), "Blue gem failed to block push");
    for (int key : {KEY_W, KEY_D, KEY_D, KEY_S, KEY_W, KEY_A, KEY_A, KEY_S, KEY_D})
        move(blocked, key);
    check(blocked.world.get(6, 3).is_movable() && blocked.progress() == 1,
          "Collected gem kept blocking the crate");

    // The same route must work when the gem covers a gate-controlling shadow.
    editor.paint(0, 0, 45);
    editor.paint(6, 3, 40);
    check(editor.stack(6, 3, first_gem_brush + 1) && !editor.stack(6, 3, first_gem_brush) &&
              !editor.stack(6, 3, 35) && !editor.stack(0, 0, first_gem_brush),
          "Only one pickup may share a shadow");
    for (const char* type : {"box", "gem"}) {
        editor.level().type = type;
        Puzzle game(editor.level(), iso, merged, &editor.board());
        direction = KEY_D;
        tap(game);
        check(!game.moves && !game.colors[0].active() && game.gems[1].total == 1,
              "Covered shadow accepted a push or lost its pickup");
        for (int key : {KEY_W, KEY_D, KEY_D, KEY_S})
            move(game, key);
        const auto cell = game.world.get(6, 3);
        check(cell.has_shadow() && cell.is_player(1) && cell.stack_size() == 2 &&
                  game.gems[1].collected == 1 && !game.solved && !game.matched,
              "Collecting the gem changed its shadow or completed the wrong goal");
        game.undo();
        check(game.world.get(6, 3).has_shadow() && game.world.get(6, 3).is_pickup() &&
                  !game.gems[1].collected && !game.pickups.collected,
              "Undo lost the covered shadow or its pickup");
        move(game, KEY_S);
        move(game, KEY_W);
        check(game.world.get(6, 3).is_walkable(), "Shadow did not clear after departure");
        for (int key : {KEY_A, KEY_A, KEY_S, KEY_D})
            move(game, key);
        check(game.matched == 1 && game.colors[0].open && game.solved != game.info.gem_goal(),
              "Exposed shadow did not accept its crate and activate the gate");
    }
    check(editor.stack(6, 3, -1) && editor.board().get(6, 3).has_shadow() &&
              editor.board().get(6, 3).is_walkable(), "Unstacking removed the shadow");
    direction = KEY_S;
}

static void test_opposite_gates(IsometricView& iso, MergedTexture& merged) {
    Editor editor(iso, merged);
    editor.paint(0, 0, 45);
    editor.paint(1, 0, 50);
    editor.paint(2, 0, 52); // No shadows for this color.
    editor.paint(3, 0, 41); // Keep the puzzle playable after matching red.
    editor.paint(5, 3, 50);
    editor.paint(5, 3, 35);
    editor.paint(6, 3, 40);
    Puzzle game(editor.level(), iso, merged, &editor.board());
    auto open = [&](int x, int y) { return game.world.get(x, y).stacked_tiles[0] == 50; };
    check(!open(0, 0) && open(1, 0) && open(5, 3), "Placed gate states lost");
    move(game, KEY_D); // The player now stands on the gate the crate just left.
    check(open(0, 0) && !open(1, 0) && open(5, 3) && game.colors[0].open == 2,
          "Opposite gates failed to switch or closed on the player");
    move(game, KEY_W);
    check(!open(5, 3) && game.colors[0].open == 1, "Vacated gate stayed open");
    move(game, KEY_D);
    move(game, KEY_S);
    check(!open(0, 0) && open(1, 0) && open(5, 3) && game.world.get(2, 0).stacked_tiles[0] == 52,
          "Breaking the match did not restore the placed gates");

    game.undo();
    check(open(0, 0) && !open(1, 0) && !open(5, 3) && game.colors[0].active() &&
              !game.world.is_tile_moving(), "Undo animated gates or lost a match");
    game.undo();
    game.undo();
    check(open(5, 3) && game.world.get(5, 3).is_player(1) && game.colors[0].open == 2,
          "Undo closed a gate under the player");
    game.undo();
    check(!open(0, 0) && open(1, 0) && game.world.get(5, 3).is_walkable_movable_stack() &&
              !game.matched && !game.world.is_tile_moving(), "Undo lost the crate on an open gate");

    editor.paint(6, 3, 35);
    editor.paint(4, 3, 50);
    Puzzle loaded(editor.level(), iso, merged, &editor.board());
    check(loaded.world.get(0, 0).is_walkable() && !loaded.world.get(1, 0).is_walkable() &&
              loaded.colors[0].open == 3,
          "Prefilled shadows should invert only unoccupied gates");
    move(loaded, KEY_W);
    check(loaded.colors[0].open == 2, "Spawn gate did not close after departure");
    direction = KEY_S;
}

static void test_undo(IsometricView& iso, MergedTexture& merged) {
    const auto set = LevelSet::read("../tests/fixtures/levels/mechanics");
    Puzzle game(set.levels[0], iso, merged);
    const auto& board = game.world;
    const std::vector<WorldElement> start(board.data(), board.data() + board.size());
    auto check_start = [&] {
        check(!game.can_undo() && !game.moves && !game.matched && !game.colors[0].open &&
                  !board.is_tile_moving() && !board.is_player_moving() &&
                  game.player.get_x() == game.info.x && game.player.get_y() == game.info.y &&
                  std::equal(start.begin(), start.end(), board.data()), "Did not restore initial state");
    };
    game.undo();
    check_start();
    direction = KEY_S;
    tap(game, true);
    game.tick();
    game.undo(); // Mid-push.
    check_start();
    tap(game, true);
    while (board.is_player_moving())
        game.tick();
    check(board.is_tile_moving(), "Expected an opening gate");
    game.undo();
    game.tick(); // A cancelled gate must never finish writing.
    check_start();
    game.elapsed = 42.5;
    for (int i = 0; i < 512; ++i) {
        move(game, KEY_W);
        move(game, KEY_S);
    }
    for (int i = 0; i < 1024; ++i) {
        check(game.can_undo() && game.moves == 1024 - i, "Lost move history");
        game.undo();
    }
    check_start();
    check(game.elapsed == 42.5, "Undo rewound time");

    Puzzle vault(set.levels[3], iso, merged);
    move(vault, KEY_S);
    move(vault, KEY_S);
    tap(vault); // Blocked push into a coin.
    vault.undo();
    check(vault.moves == 1 && !vault.colors[0].open, "Blocked move consumed an undo");
    vault.expired = true;
    vault.undo();
    check(!vault.can_undo() && vault.expired && vault.moves == 1, "Undo bypassed timeout");

    // Overlapping area effects must save each original stack exactly once.
    World area(3, 3, iso, merged);
    for (usize i = 0; i < area.size(); ++i)
        area.set(i % 3, i / 3, El({0}, {u8(i), WorldElement::SKIP, 14, WorldElement::END}));
    const auto mark = area.begin_changes();
    for (usize i = 0; i < area.size(); ++i) {
        area.unset(i % 3, i / 3);
        area.set(i % 3, i / 3, El(0, 18));
    }
    area.end_changes();
    check(area.begin_changes() - mark == area.size(), "Duplicate cell changes in history");
    area.end_changes();
    area.undo_changes(mark);
    for (usize i = 0; i < area.size(); ++i)
        check(area.get(i % 3, i / 3) == WorldElement(El({0}, {u8(i), WorldElement::SKIP, 14, WorldElement::END})),
              "Area undo lost a stack");
    direction = KEY_S;
}

static void test_editor_strokes(IsometricView& iso, MergedTexture& merged) {
    Editor editor(iso, merged);
    auto& level = editor.level();
    auto empty = [&](int x, int y) { return editor.board().get_ref(x, y).empty(); };
    editor.paint(4, 0, 5);
    for (int tile : {3, -1}) {
        editor.begin_stroke(0, 0, tile, false, false);
        editor.drag_stroke(2, 0, false);
        editor.drag_stroke(3, -1, false);
        editor.drag_stroke(6, 0, false);
        editor.drag_stroke(8, 0, true);
        for (int x = 0; x < 9; ++x)
            check(empty(x, 0) == (x != 4 && (tile < 0 || (x > 2 && x < 6))), "Stroke missed re-entry or bridged a gap");
    }
    editor.undo();
    check(!empty(0, 0) && !empty(8, 0), "Resumed erase split undo history");
    editor.undo();
    check(empty(0, 0) && empty(8, 0), "Resumed brush split undo history");
    editor.undo();

    editor.begin_stroke(3, 2, 15, true, false);
    editor.drag_stroke(7, 6, false);
    check(empty(3, 2) && level.x == 4, "Rectangle changed the board before release");
    editor.drag_stroke(-5, -3, true);
    for (int y = 0; y < 7; ++y)
        for (int x = 0; x < 9; ++x)
            check(empty(x, y) == (x > 3 || y > 2), "Incorrect reversed rectangle clipping");
    editor.begin_stroke(0, 0, 19, true, true);
    editor.drag_stroke(3, 2, true);
    check(editor.board().get(3, 2).stack_size() == 2, "Rectangle did not stack");
    editor.begin_stroke(-2, -3, -1, true, false);
    editor.drag_stroke(12, 9, true);
    check(level.x == USIZEMAX && empty(0, 0) && empty(3, 2), "Cross-board erase missed a stack or spawn");
    editor.begin_stroke(-3, 0, 15, true, false);
    editor.drag_stroke(-1, 6, true);
    check(empty(0, 0), "Outside rectangle painted the border");
    editor.undo();
    check(level.x == 4 && editor.board().get(0, 0).stack_size() == 2 && !empty(3, 2),
          "Empty rectangle consumed undo or erase was not one edit");
    editor.begin_stroke(0, 0, 55, true, false);
    editor.drag_stroke(2, 1, true);
    check(level.x == 2 && level.y == 1 && !empty(0, 0), "Player rectangle cleared extra cells");
}

static void test_editor(IsometricView& iso, MergedTexture& merged, const std::string& root) {
    Editor editor(iso, merged);
    editor.set.name = "Workshop";
    editor.set.author = "Player";
    editor.level().hint = "Move east.";
    editor.level().timeout = 75;
    check(!editor.stack(0, 0, -1), "Shift erase changed empty floor");
    check(!editor.stack(4, 3, 15), "Stack covered the player start");
    editor.paint(1, 2, 15);
    check(!editor.stack(1, 2, -1), "Shift erase removed the base");
    check(editor.stack(1, 2, 19), "Could not add a wall layer");
    editor.undo();
    check(editor.board().get(1, 2).stack_size() == 1, "Stack undo lost the base");
    editor.undo(true);
    check(editor.stack(1, 2, WorldElement::SKIP) && editor.stack(1, 2, 14), "Multipart stack failed");
    const auto tower = editor.board().get(1, 2);
    check(tower.stacked_tiles == u8_8{15, 19, WorldElement::SKIP, 14, WorldElement::END},
          "Wrong multipart stack order");
    for (int i = 0; i < 3; ++i)
        check(editor.stack(1, 2, i), "Stack rejected a valid layer");
    const auto full = editor.board().get(1, 2);
    check(full.stack_size() == 7 && full.stacked_tiles[7] == WorldElement::END &&
              !editor.stack(1, 2, 1) && editor.board().get(1, 2) == full, "Stack overflow");
    editor.undo();
    check(editor.board().get(1, 2).stack_size() == 6, "Rejected edit consumed undo");
    editor.undo(true);
    for (int i = 0; i < 3; ++i)
        check(editor.stack(1, 2, -1), "Could not unstack one layer");
    check(editor.board().get(1, 2) == tower, "Unstack damaged lower layers");
    editor.paint(5, 3, 35);
    editor.paint(6, 3, 40);
    check(editor.stack(6, 3, 35) && !editor.stack(6, 3, 15), "Invalid target stack");
    check(editor.stack(6, 3, -1) && !editor.stack(6, 3, -1), "Shift erase removed a shadow");
    editor.paint(6, 3, 35);
    check(editor.board().get(6, 3).is_walkable_movable_stack(), "Could not stack a crate on a target");
    editor.paint(6, 3, -1);
    editor.paint(1, 2, -1, false);
    check(editor.board().get(6, 3).empty() && editor.board().get(1, 2).empty(),
          "Right-drag left part of a stack or its base");
    editor.undo();
    check(editor.board().get(6, 3).is_walkable_movable_stack() && editor.board().get(1, 2) == tower,
          "Undo did not restore the full stacks");
    check(editor.stack(6, 3, -1) && editor.board().get(6, 3).is_walkable(),
          "Shift erase should leave the target");
    editor.resize(6, 5);
    editor.undo();
    check(editor.board().width() == 9 && editor.board().get(6, 3).is_walkable(), "Resize undo lost a target");
    editor.undo(true);
    check(editor.board().width() == 6, "Resize redo failed");
    editor.undo();
    Puzzle preview(editor.level(), iso, merged, &editor.board());
    move(preview, KEY_D);
    check(preview.solved && editor.board().get(5, 3).is_movable(), "Playtest changed the edited board");

    editor.add_level(5, 4);
    editor.paint(1, 1, 55);
    editor.paint(2, 1, 37);
    editor.paint(3, 1, 42);
    editor.set.tracks[7].source = "a=t>>4,\na==1 ? '\\n'.charCodeAt(0) : a";
    editor.set.tracks[7].author = "Composer";
    editor.set.tracks[7].description = "Test melody";
    editor.set.music = 7;
    editor.set.levels[0].track = LevelSet::defaultBase;
    editor.level().track = 7;
    editor.save(root);
    LevelLibrary library;
    library.scan(root);
    check(library.errors.empty() && library.sets.size() == 1, "Editor output missing from library");
    auto& set = library.sets[0];
    check(set.tracks.at(7).source == editor.set.tracks.at(7).source && set.levels[1].track == 7 &&
              set.levels[0].track == LevelSet::defaultBase && set.tracks.size() == 1 &&
              set.track(7)->author == "Composer" && set.track(7)->description == "Test melody" &&
              set.music == 7 && set.track(LevelSet::defaultBase),
          "Editor lost music");
    const int global = LevelSet::defaultBase + 1;
    auto selection = set.levels[0];
    check(set.music_for(selection, global) == set.track(LevelSet::defaultBase), "Level music lost priority");
    selection.track = -1;
    check(set.music_for(selection, global) == set.track(7), "Levelset music missing");
    LevelSet empty;
    check(empty.music_for(selection, global) == LevelSet::default_track(global) &&
              empty.music_for(selection, -1) == nullptr, "Global music fallback failed");
    check(set.name == "Workshop" && set.author == "Player" && set.levels.size() == 2 &&
              set.levels[0].timeout == 75 && set.levels[0].hint == "Move east." && set.levels[1].x == 1 &&
              set.levels[1].height == 4,
          "Editor lost metadata");
    for (auto& level : set.levels) {
        Puzzle game(level, iso, merged);
        move(game, KEY_D);
        check(game.solved, "Saved level could not be completed");
    }
    Editor loaded(iso, merged);
    loaded.open(set);
    check(loaded.board().get(1, 2) == tower, "Save lost multipart layers");
    loaded.paint(0, 0, 22);
    loaded.save(root);
    library.scan(root);
    check(library.sets.size() == 1, "Saving again duplicated the set");
    loaded.open(library.sets[0]);
    check(loaded.board().get(0, 0).stacked_tiles[0] == 22, "Board edit did not persist");
    loaded.paint(4, 3, -1);
    bool rejected = false;
    try {
        loaded.save(root);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    check(rejected, "Saved without a start");
    loaded.open(library.sets[0]);
    check(loaded.level().x == 4, "Failed save damaged the previous set");
    loaded.remove_level();
    loaded.save(root);
    library.scan(root);
    check(library.sets[0].levels.size() == 1 && library.sets[0].levels[0].width == 5,
          "Removing a level broke level IDs");
    loaded.level().type = "gem";
    loaded.paint(1, 1, first_item_brush);
    loaded.save(root);
    library.scan(root);
    check(!library.sets.at(0).levels.at(0).playable(), "Nitro counted toward the gem goal");
    loaded.paint(2, 1, 42);
    check(loaded.stack(2, 1, first_gem_brush), "Could not place a coin on a shadow");
    loaded.save(root);
    library.scan(root);
    const auto& covered = library.sets.at(0).levels.at(0);
    check(covered.gem_goal() && covered.playable(), "Covered pickup saved as a draft");
    Puzzle coin(covered, iso, merged);
    check(coin.items[0] == 1 && coin.targets() == 1, "Saved Nitro did not round-trip");
    move(coin, KEY_D);
    check(coin.solved && coin.world.get(2, 1).has_shadow(), "Saved pickup lost its shadow");

    const auto starter = LevelSet::read("../tests/fixtures/levels/mechanics");
    loaded.open(starter);
    loaded.save(root);
    library.scan(root);
    check(library.sets.size() == 2, "Imported set should be saved separately");
    const auto& copy = library.sets[library.sets[0].levels.size() == starter.levels.size() ? 0 : 1];
    check(copy.levels.size() == starter.levels.size() && copy.levels[2].gem_goal() && copy.levels[2].playable(),
          "Saving a mixed set lost its gem goal");
    Puzzle saved(copy.levels[2], iso, merged);
    check(saved.targets() == 6 && saved.gems[1].total == 1, "Gem board did not round-trip");
    direction = KEY_S;
}

// Compare each rendered pose with its atlas frame, including the exact
// tick on which a held move crosses into the next tile.
static void test_motion(IsometricView& iso, MergedTexture& merged, RenderTexture2D target) {
    Editor editor(iso, merged);
    editor.paint(1, 2, 55);
    editor.paint(0, 6, 40); // Off-screen target keeps the puzzle active.
    Puzzle game(editor.level(), iso, merged, &editor.board());
    Puzzle single(editor.level(), iso, merged, &editor.board());
    single.stepMode = StepMode::Single;
    direction = pressed = KEY_D;
    single.advance(.5, .04, true);
    pressed = KEY_NULL;
    single.advance(.5, .04, true);
    check(single.moves == 1 && single.player.get_x() == 2, "Single repeated a held press");
    single.player.layout = MovementLayout::WQAS;
    direction = pressed = KEY_S;
    single.advance(.01, .04, false);
    direction = pressed = KEY_A;
    single.advance(.01, .04, false);
    direction = pressed = KEY_NULL;
    single.advance(.5, .04, false);
    check(single.moves == 3 && single.player.get_x() == 3 && single.player.get_y() == 3,
          "Single lost a quick turn during a step");

    auto pose = [&](float x, int frame) {
        Image actual = render(game.world, target);
        BeginTextureMode(target);
        ClearBackground(BLACK);
        iso.draw_tile(3, frame, {x, 2});
        EndTextureMode();
        Image expected = LoadImageFromTexture(target.texture);
        check(std::memcmp(actual.data, expected.data, actual.width * actual.height * 4) == 0,
              "Wrong walking or rolling frame");
        UnloadImage(expected);
        UnloadImage(actual);
    };
    const double tick = 1.0 / 32;
    const int steps = util::cfg_usize("Settings.Timing", "ACTION_STEPS");
    direction = KEY_D;
    for (int i = 0; i <= 2 * steps; ++i) {
        game.advance(i ? tick : 0, tick, false);
        pose(1 + float(i) / steps, 4 + (i / 2) % 4);
    }
    for (int i = 0; i <= steps; ++i) {
        game.advance(i ? tick / 2 : 0, tick, true);
        pose(3 + float(i) / steps, 12 + (2 * steps + i) % 4);
    }
    check(game.moves == 4, "Held movement did not chain");
    direction = 0;
    game.advance(steps * tick / 2, tick, true);
    check(!game.world.is_player_moving() && game.moves == 4, "Release queued an extra move");
    pose(5, 0);
    direction = KEY_A;
    game.advance(0, tick, false);
    pose(5, 8);
    game.advance(tick, tick, false);
    game.advance(0, tick, true);
    pose(5 - 1.f / steps, 13);
    game.advance((4 * steps - 1) * tick / 2, tick, true);
    pose(1, 12);
    game.advance(steps * tick / 2, tick, true);
    check(!game.world.is_player_moving() && game.player.get_x() == 0,
          "Held movement continued through the board edge");
    pose(0, 0);
    game.undo();
    check(game.moves == 8 && game.player.get_x() == 1, "Sprint undo crossed a tile boundary");
    pose(1, 0);

    // The robot walks toward the player from the opposite direction. Both
    // switch to the rolling row immediately, including mid-transition.
    Editor chase(iso, merged);
    chase.paint(1, 4, 55);
    chase.paint(1, 1, robot_brush);
    chase.paint(0, 6, 40);
    Puzzle actors(chase.level(), iso, merged, &chase.board());
    auto actor_pose = [&](int ticks, int playerFrame, int robotFrame) {
        const float distance = float(ticks) / steps;
        Image actual = render(actors.world, target);
        BeginTextureMode(target);
        ClearBackground(BLACK);
        iso.draw_tile(3, robotFrame, {1, 1 + distance}, WorldElement::ROBOT_TINT);
        iso.draw_tile(3, playerFrame, {1, 4 - distance});
        EndTextureMode();
        Image expected = LoadImageFromTexture(target.texture);
        check(std::memcmp(actual.data, expected.data, actual.width * actual.height * 4) == 0,
              "Robot walking direction or sprint animation differs from the atlas");
        UnloadImage(expected);
        UnloadImage(actual);
    };
    direction = KEY_W;
    actors.advance(tick, tick, false);
    actor_pose(1, 4, 8);
    actors.advance(0, tick, true);
    actor_pose(1, 13, 13);
    actors.advance(tick / 2, tick, true);
    actor_pose(2, 14, 14);
    actors.advance(0, tick, false);
    actor_pose(2, 5, 9);
    actors.undo();
    actors.advance(0, tick, true);
    actor_pose(0, 12, 12);

    // A held push must wait for the gate animation before starting another move.
    Puzzle gate(LevelSet::read("../tests/fixtures/levels/mechanics").levels[0], iso, merged);
    direction = KEY_S;
    gate.advance(steps * tick / 2, tick, true);
    check(gate.moves == 1 && gate.world.is_tile_moving() && !gate.world.is_player_moving(),
          "Continuous movement skipped the gate animation");
    direction = KEY_W;
    gate.advance(WorldTransition::VERTICAL_STEPS * tick / 2, tick, true);
    check(gate.moves == 2 && gate.world.is_player_moving() && gate.world.get(4,3).is_walkable(),
          "Held movement failed to resume after a gate lowered");
    direction = KEY_S;
}

static void test_zoom_limit(Atlas& graphics) {
    for (float limit : {2.25f, 148.f / 96.f}) {
        float zoom = wheel_zoom(1, 16, 1.1f, 0.4f, limit);
        for (int i = 0; i < 10; ++i)
            zoom = wheel_zoom(zoom, 1, 1.1f, 0.4f, limit);
        check(zoom == limit, "Zoom went past the visible limit");
        zoom = wheel_zoom(zoom, -1, 1.1f, 0.4f, limit);
        check(zoom < limit, "First reverse wheel step did not zoom out");
        check(std::abs(wheel_zoom(zoom, 1, 1.1f, 0.4f, limit) - limit) < 1e-6f,
              "One wheel step did not return to maximum zoom");
    }
    IsometricView view({800, 600});
    view.load(graphics, 225.f / 18);
    view.set_camera({0, 0});
    view.step_camera(0, 0);
    view.set_camera({1, 0}); // 112.5 px horizontal movement leaves a half-pixel remainder.
    view.step_camera(0, 0);
    const auto atLimit = view.get_position();
    for (int i = 0; i < 5; ++i) {
        view.step_camera(1.f / 60, 0);
        const auto pos = view.get_position();
        check(pos.x == atLimit.x && pos.y == atLimit.y, "Stationary camera drifted at maximum zoom");
    }
}

static void test_sprint_camera(Atlas& graphics, Atlas& player) {
    IsometricView view({800, 600});
    const float side = 225;
    view.load(graphics, side / 18);
    for (int i = 1; i <= 3; ++i)
        view.load(player, side / 32);
    const float speed = 2.f / (0.0375f * 4);
    for (int fps : {30, 60, 144}) {
        for (f32_2 dir : {f32_2{1, 0}, f32_2{-1, 0}, f32_2{0, 1}, f32_2{0, -1}}) {
            view.set_camera({50, 50});
            for (int i = 0; i < fps * 3; ++i) {
                float distance = speed * i / fps;
                float destination = floorf(distance) + 1;
                float drawn = floorf(distance * 4) / 4;
                view.target_camera({50 + dir.x * destination, 50 + dir.y * destination});
                view.step_camera(1.f / fps, 0, speed, 65);
                auto sprite = view.sprite_origin(50 + dir.x * drawn, 50 + dir.y * drawn, 3);
                float x = sprite.x + view.get_position().x, y = sprite.y + view.get_position().y;
                check(x >= 0 && x + side <= 800 && y >= 65 && y + side <= 533,
                      "Sprinting player left the gameplay viewport");
            }
        }
    }
}

static void test_gate_slide(IsometricView& iso, MergedTexture& merged, RenderTexture2D target) {
    World gate(3, 3, iso, merged);
    const int steps = WorldTransition::VERTICAL_STEPS;
    std::vector<Image> opening;
    for (bool lower : {true, false}) {
        gate.unset(1, 1);
        using Motion = WorldTransition::Motion;
        gate.move_tile(WorldTransition::vertical(1, 1, lower ? Motion::Lower : Motion::Raise,
                                                 El(0, 45), El(0, lower ? 50 : 45)));
        for (int i = 0; i <= steps; ++i) {
            BeginTextureMode(target);
            ClearBackground(BLANK);
            gate.draw();
            EndTextureMode();
            Image frame = LoadImageFromTexture(target.texture);
            if (lower) {
                opening.push_back(frame);
            } else {
                check(!std::memcmp(frame.data, opening[steps-i].data, frame.width * frame.height * 4),
                      "Gate closing did not reverse the opening frames");
                UnloadImage(frame);
            }
            if (i < steps)
                gate.step_transitions();
        }
    }
    // Render textures are bottom-up. During the slide each column stays
    // anchored to the raised silhouette. The authored lowered plate has a
    // one-texel lip on alternating columns, so compare it directly below.
    int columns = 0;
    for (int x = 0; x < target.texture.width; ++x) {
        int base = -1, previous = target.texture.height;
        for (int i = 0; i <= steps; ++i) {
            int bottom = -1, top = -1;
            for (int y = 0; y < target.texture.height; ++y) {
                if (GetImageColor(opening[i], x, y).a) {
                    if (bottom < 0) bottom = y;
                    top = y;
                }
            }
            if (i == 0) base = bottom;
            if (i < steps)
                check(bottom == base, "Moving gate changed its footprint");
            if (base >= 0) {
                check(top < previous, "Gate did not slide down");
                previous = top;
            }
        }
        if (base >= 0) ++columns;
    }
    check(columns > 0, "Gate did not render");
    BeginTextureMode(target);
    ClearBackground(BLANK);
    iso.draw_tile(0, 50, {1, 1});
    EndTextureMode();
    Image plate = LoadImageFromTexture(target.texture);
    check(!std::memcmp(plate.data, opening.back().data, plate.width * plate.height * 4),
          "Lowered gate did not settle on its plate");
    UnloadImage(plate);
    for (auto frame : opening)
        UnloadImage(frame);
}

static void test_floor(Atlas& graphics, RenderTexture2D target) {
    Color dark = {55, 65, 99, 255}, light = {62, 72, 107, 255};
    CheckerFloor floor(dark, light);
    IsometricView view({512, 512}, {212, 48});
    view.load(graphics, 80.f / 18);
    for (float scale : {1.f, 1.137f}) {
        if (scale != 1.f) {
            dark = {99, 55, 65, 255};
            light = {107, 62, 72, 255};
            floor.set_colors(dark, light);
            view.set_camera({1.25f, 0.75f});
            view.update_scale(scale, 0);
        }
        BeginTextureMode(target);
        ClearBackground(BLACK);
        floor.draw(view, 4, 3);
        EndTextureMode();
        Image image = LoadImageFromTexture(target.texture);
        const auto camera = view.get_position();
        const float side = std::round(80.f * scale);
        for (int y = -1; y <= 3; ++y) {
            for (int x = -1; x <= 4; ++x) {
                // Sample at the player's feet, also checking one cell outside each edge.
                auto origin = view.to_isometric(x, y, 0);
                int px = int(camera.x + origin.x + side / 2);
                int py = int(camera.y + origin.y + side * 0.75f);
                if (px < 0 || px >= image.width || py < 0 || py >= image.height)
                    continue;
                Color sample = GetImageColor(image, px, image.height - 1 - py);
                bool inside = x >= 0 && x < 4 && y >= 0 && y < 3;
                Color expected = !inside ? BLACK : (x + y) % 2 ? light : dark;
                check(ColorToInt(sample) == ColorToInt(expected), "Floor checker misaligned or out of bounds");
            }
        }
        UnloadImage(image);
    }
}

static void test_robots(IsometricView& iso, MergedTexture& merged, const std::string& root) {
    Editor editor(iso, merged);
    editor.resize(7, 3);
    editor.paint(4, 2, 55);
    for (int x = 0; x < 7; ++x)
        editor.paint(x, 1, 0);
    editor.paint(0, 0, 50);
    check(editor.stack(0, 0, robot_brush) && !editor.stack(0, 0, robot_brush) &&
          !editor.stack(1, 1, robot_brush), "Invalid robot stack rules");
    editor.paint(2, 0, 35);
    editor.paint(4, 0, 40);
    editor.paint(6, 2, 45);
    editor.save(root);
    LevelLibrary library;
    library.scan(root);
    check(library.sets.size() == 1, "Robot levelset not saved");
    editor.open(library.sets.front());
    check(editor.board().get(0, 0).is_robot(1), "Robot missing after round trip");
    Puzzle room(editor.level(), iso, merged, &editor.board());
    auto target = LoadRenderTexture(512, 512);
    compare(room.world, target);
    direction = KEY_D;
    tap(room);
    room.tick();
    compare(room.world, target);
    UnloadRenderTexture(target);
    room.undo();
    check(room.world.get(0, 0).is_robot(1) && !room.world.is_tile_moving(), "Mid-step robot Undo failed");
    for (int key : {KEY_D, KEY_A, KEY_D}) {
        direction = pressed = key;
        room.advance(0, .04, false);
        direction = pressed = KEY_NULL;
        room.advance(.5, .04, false);
    }
    check(room.solved && room.world.get(3, 0).is_robot() && room.world.get(4, 0).is_walkable_movable_stack()
          && room.world.get(6, 2).is_walkable(), "Enclosed robot failed to push onto shadow and open gate");
    Puzzle replay(editor.level(), iso, merged, &editor.board(), room.completed_replay("Robots"));
    replay.advance(10, .04, false);
    check(replay.solved && replay.world.get(3, 0).is_robot(), "Robot replay diverged");
    room.undo();
    check(room.world.get(2, 0).is_robot() && room.world.get(3, 0).is_movable() &&
          !room.world.get(6, 2).is_walkable(), "Robot push or gate Undo failed");

    // Every corner and both directions around a 2x2 board. The robot
    // beside the destination must hold the exit while the other follows.
    for (int x : {0, 1}) for (int y : {0, 1}) {
        for (bool horizontal : {false, true}) {
            Editor corner(iso, merged);
            corner.resize(2, 2);
            const int tx = horizontal ? 1 - x : x;
            const int ty = horizontal ? y : 1 - y;
            corner.paint(x, y, 55);
            corner.paint(tx, ty, 40);
            corner.paint(1 - tx, 1 - ty, robot_brush);
            corner.paint(1 - x, 1 - y, robot_brush);
            Puzzle trap(corner.level(), iso, merged, &corner.board());
            move(trap, horizontal ? (x ? KEY_A : KEY_D) : (y ? KEY_W : KEY_S));
            check(trap.world.get(x, y).is_robot() && trap.world.get(1 - x, 1 - y).is_robot(),
                  "Robot left the corner exit open");
            for (int key : {KEY_A, KEY_D, KEY_W, KEY_S}) {
                direction = key;
                tap(trap);
                check(trap.moves == 1, "Player escaped a two-robot corner lock");
            }
        }
    }

    // One robot can only follow into the center. The other can also flank
    // the player. Cover every facing and both sides, independent of ID order.
    for (int key : {KEY_A, KEY_D, KEY_W, KEY_S}) {
        const int dx = (key == KEY_D) - (key == KEY_A);
        const int dy = (key == KEY_S) - (key == KEY_W);
        for (int side : {-1, 1}) {
            Editor flank(iso, merged);
            flank.resize(3, 3);
            flank.paint(1, 1, 55);
            flank.paint(1 + dx, 1 + dy, 40);
            flank.paint(1 - dx, 1 - dy, robot_brush);
            const int x = 1 + side * dy, y = 1 - side * dx;
            flank.paint(x, y, robot_brush);
            Puzzle chase(flank.level(), iso, merged, &flank.board());
            move(chase, key);
            check(chase.world.get(1, 1).is_robot() && chase.world.get(x + dx, y + dy).is_robot(),
                  "Robot pushed its partner instead of taking the free flank");
        }
    }

    Editor line(iso, merged);
    line.paint(0, 0, 40);
    for (int x : {1, 2, 3})
        line.paint(x, 3, robot_brush);
    Puzzle train(line.level(), iso, merged, &line.board());
    direction = KEY_A;
    tap(train);
    check(!train.moves && !train.world.is_tile_moving(), "Opposing robot should block the turn");
    move(train, KEY_D);
    for (int x : {2, 3, 4})
        check(train.world.get(x, 3).has_robot(), "Robot train failed to follow player");
    check(train.world.get(1, 3).empty(), "Robot was duplicated");

    line.paint(1, 3, -1);
    line.paint(2, 3, -1);
    line.paint(5, 3, robot_brush);
    Puzzle split(line.level(), iso, merged, &line.board());
    move(split, KEY_W);
    check(split.world.get(4, 3).has_robot() && split.world.get(5, 2).has_robot(),
          "Equal choices should favor the vacated square, then the open flank");

    // With both flanks blocked, the second robot must still push the first.
    line.paint(3, 2, 0);
    line.paint(5, 2, 0);
    Puzzle clash(line.level(), iso, merged, &line.board());
    move(clash, KEY_W);
    check(clash.world.get(3, 3).has_robot() && clash.world.get(4, 3).has_robot() &&
          clash.world.get(5, 3).empty(), "Contested square did not resolve in board order");

    line.paint(3, 2, -1);
    line.paint(5, 2, -1);
    line.paint(5, 3, 35);
    line.paint(7, 3, robot_brush);
    Puzzle pushing(line.level(), iso, merged, &line.board());
    move(pushing, KEY_D);
    check(pushing.world.get(4, 3).has_robot() && pushing.world.get(5, 3).is_player() &&
          pushing.world.get(6, 3).is_movable(), "Robot entered a reserved player or crate destination");

    line.paint(4, 3, first_item_brush);
    line.paint(4, 3, 55);
    Puzzle nitro(line.level(), iso, merged, &line.board());
    direction = KEY_NULL;
    control = true;
    nitro.advance(0, .04, false);
    control = false;
    nitro.advance(.5, .04, false);
    check(nitro.world.get(3, 3).empty(), "Nitro did not remove the adjacent robot");
    nitro.undo();
    check(nitro.world.get(3, 3).is_robot(), "Undo did not restore the robot");

    for (int obstacle : {first_item_brush, first_gem_brush, 45, 35}) {
        editor.paint(1, 0, obstacle);
        Puzzle blocked(editor.level(), iso, merged, &editor.board());
        move(blocked, KEY_D);
        check(blocked.world.get(0, 0).is_robot(1) &&
              blocked.world.get(1, 0) == editor.board().get(1, 0), "Robot crossed an obstacle");
    }
    direction = KEY_S;
}

static void test_pushes(float size, const char* root) {
    Atlas graphics("res/graphics.rgba8.dds", 18);
    Atlas animated("res/a_items.rgb5a1.dds", 32);
    Atlas items("res/s_items.rgb5a1.dds", 32);
    Atlas player("res/player.rgb5a1.dds", 32);
    IsometricView iso({512, 512}, {312, 64});
    iso.load(graphics, size / 18);
    iso.load(animated, size / 32);
    iso.load(items, size / 32);
    iso.load(player, size / 32);
    auto merged = MergedTexture::build({&graphics, &animated, &items, &player});
    if (size == 128) {
        test_levels(iso, merged);
        test_movement_layouts(iso, merged);
        test_editor_strokes(iso, merged);
        test_items(iso, merged);
        test_gems(iso, merged);
        test_opposite_gates(iso, merged);
        test_undo(iso, merged);
        if (root) {
            test_robots(iso, merged, std::string(root) + "-robots");
            test_replays(iso, merged, root);
            test_editor(iso, merged, root);
        }
    }
    World world(8, 8, iso, merged);
    ActionManager input(world);
    input.set(2, 1);
    world.set(2, 2, El::MOVABLE_CRATE_BLANK());
    world.set(2, 3, El::MOVABLE_CRATE_SHADOW_BLANK());
    world.set(2, 4, El::MOVABLE_CRATE_SHADOW_RED());
    auto target = LoadRenderTexture(512, 512);
    if (size == 128) {
        test_zoom_limit(graphics);
        test_sprint_camera(graphics, player);
        test_gate_slide(iso, merged, target);
        test_floor(graphics, target);
    }
    if (size == 128)
        test_motion(iso, merged, target);
    // At (1,1) the unadjusted sprite starts a quarter tile below the camera
    // origin. The player should start exactly at it in both draw paths.
    if (size == 128) {
        World standing(3, 3, iso, merged);
        standing.set(1, 1, El::PLAYER_IDLE());
        Image actual = render(standing, target);
        BeginTextureMode(target);
        ClearBackground(BLACK);
        player.draw(0, f32_2{312 - size / 2, 64}, size / 32, size / 32);
        EndTextureMode();
        Image expected = LoadImageFromTexture(target.texture);
        check(std::memcmp(actual.data, expected.data, actual.width * actual.height * 4) == 0,
              "Player feet are not centered on the ground diamond");
        UnloadImage(expected);
        UnloadImage(actual);
        compare(standing, target);
        for (int i = 0; i < 24; ++i) {
            if (i == 0)
                standing.set(1, 1, El(1, 48, 8));
            if (i == 8) {
                WorldElement covered = El::MOVABLE_CRATE_SHADOW_RED();
                covered.push_end(El(1, 48, 8));
                standing.set(1, 1, covered);
            }
            if (i == 16)
                standing.toggle_batch_statics();
            // The merged RGBA8 copy and native RGB5A1 sampler can round a channel
            // differently by one unit. Check each pose and its exact lifted position.
            Image cached = render(standing, target);
            BeginTextureMode(target);
            ClearBackground(BLACK);
            if (i >= 8)
                graphics.draw(40, f32_2{312 - size / 2, 64 + size / 4}, size / 18, size / 18);
            animated.draw(48 + i % 8, f32_2{312 - size / 2, 64}, size / 32, size / 32);
            EndTextureMode();
            Image pose = LoadImageFromTexture(target.texture);
            const auto* pixels = static_cast<const u8*>(cached.data);
            check(std::equal(pixels, pixels + cached.width * cached.height * 4,
                             static_cast<const u8*>(pose.data), [](int a, int b) { return std::abs(a - b) <= 1; }),
                  "Animated pickup is misaligned or on the wrong frame");
            UnloadImage(pose);
            UnloadImage(cached);
            standing.step_animations();
        }
    }
    // At fractional player scales, nearest sampling ties can differ between
    // atlases. During pushes the player uses the same atlas in both paths.
    if (size == 128)
        compare(world, target);
    else
        UnloadImage(render(world, target));
    const usize steps = util::cfg_usize("Settings.Timing", "ACTION_STEPS");
    for (usize y = 2; y <= 4; ++y) {
        std::fprintf(stderr, "%.0f px, push to row %zu\n", size, y);
        input.step();
        check(world.is_tile_moving(), "Push did not start");
        for (usize i = 0; i < steps; ++i) {
            compare(world, target);
            check(!world.cache().has_cell(2, 1), "Vacated cell retained geometry");
            if (y >= 3)
                check(world.get(2, y).is_walkable(), "Source shadow vanished during push");
            world.step_transitions();
        }
        check(!world.is_player_moving() && !world.is_tile_moving(), "Push did not finish");
        if (size == 128)
            compare(world, target);
    }
    check(world.get(2, 3).stacked_tiles[0] == 44 && world.get(2, 4).stacked_tiles[0] == 40 &&
              world.get(2, 5).is_movable(),
          "Push changed shadow or crate identity");
    direction = KEY_A;
    World edge(3, 2, iso, merged);
    ActionManager walker(edge);
    walker.set(1, 0);
    edge.set(0, 0, El::MOVABLE_CRATE_RED());
    walker.step();
    check(!edge.is_player_moving() && !edge.is_tile_moving(), "Pushed beyond left edge");
    walker.set(0, 1);
    walker.step();
    check(!edge.is_player_moving(), "Walked beyond left edge");
    direction = KEY_S;
    walker.step();
    check(!edge.is_player_moving(), "Walked beyond bottom edge");

    WorldElement stack = El({0, 0}, {15, 19, WorldElement::END});
    edge.move_tile(WorldTransition({1, 1}, 2, 1, {0.5f, 0}, stack, stack, 2));
    edge.step_transitions();
    check(edge.is_tile_moving() && edge.get(2, 1).empty(), "Stack moved twice in one tick");
    edge.step_transitions();
    check(!edge.is_tile_moving() && edge.get(2, 1) == stack, "Stack failed to land");
    UnloadRenderTexture(target);
}

int main(int argc, char** argv) {
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(512, 512, "Push regression");
    check(IsWindowReady(), "No graphics context");
    test_pushes(128, argc > 1 ? argv[1] : nullptr);
    test_pushes(100, nullptr);
    CloseWindow();
}
