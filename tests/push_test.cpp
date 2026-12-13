// Run from static/ with a display or xvfb-run. Link with -Wl,--wrap=IsKeyDown.
#include "editor.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

static int direction = KEY_S;
extern "C" bool __wrap_IsKeyDown(int key) {
    return key == direction;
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

static void move(Puzzle& game, int key) {
    direction = key;
    game.input();
    check(game.world.is_player_moving(), "Unexpected blocked move");
    for (int i = 0; i < 270 && (game.world.is_player_moving() || game.world.is_tile_moving()); ++i)
        game.tick();
    check(!game.world.is_player_moving() && !game.world.is_tile_moving(), "Unfinished move");
}

static void test_levels(IsometricView& iso, MergedTexture& merged) {
    const auto set = LevelSet::read("levels/first_steps");
    check(set.levels.size() == 2 && set.levels[1].timeout == 120, "Missing starter levels");
    Puzzle first(set.levels[0], iso, merged);
    check(first.world.get(4, 3).stacked_tiles[0] == 45, "Red gate should start raised");
    move(first, KEY_S);
    check(first.matched == 1 && first.world.get(4, 3).is_walkable(), "Gate did not lower");
    for (int key : {KEY_W, KEY_D, KEY_D, KEY_D, KEY_W, KEY_D, KEY_S})
        move(first, key);
    check(first.solved && first.moves == 8, "First level failed");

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

static void test_editor(IsometricView& iso, MergedTexture& merged, const std::string& root) {
    Editor editor(iso, merged);
    editor.set.name = "Workshop";
    editor.set.author = "Player";
    editor.level().hint = "Move east.";
    editor.level().timeout = 75;
    editor.paint(5, 3, 35);
    editor.paint(6, 3, 40);
    editor.paint(6, 3, 35);
    check(editor.board().get(6, 3).is_walkable_movable_stack(), "Could not stack a crate on a target");
    editor.paint(6, 3, -1);
    check(editor.board().get(6, 3).is_walkable(), "Erasing a crate destroyed its target");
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
    editor.save(root);
    LevelLibrary library;
    library.scan(root);
    check(library.errors.empty() && library.sets.size() == 1, "Editor output missing from library");
    auto& set = library.sets[0];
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
    loaded.open(LevelSet::read("levels/first_steps"));
    loaded.save(root);
    library.scan(root);
    check(library.sets.size() == 2, "Imported set should be saved separately");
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
        if (root)
            test_editor(iso, merged, root);
    }
    World world(8, 8, iso, merged);
    ActionManager input(world);
    input.set(2, 1);
    world.set(2, 2, El::MOVABLE_CRATE_BLANK());
    world.set(2, 3, El::MOVABLE_CRATE_SHADOW_BLANK());
    world.set(2, 4, El::MOVABLE_CRATE_SHADOW_RED());
    auto target = LoadRenderTexture(512, 512);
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
