// Run from static/ with a display or xvfb-run. Link with -Wl,--wrap=IsKeyDown.
#include "actionmgr.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

static int direction = KEY_S;
extern "C" bool __wrap_IsKeyDown(int key) { return key == direction; }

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

static void test_pushes(float size) {
    Atlas graphics("res/graphics.rgba8.dds", 18);
    Atlas animated("res/a_items.rgb5a1.dds", 32);
    Atlas items("res/s_items.rgb5a1.dds", 32);
    Atlas player("res/player.rgb5a1.dds", 32);
    IsometricView iso({512,512}, {312,64});
    iso.load(graphics, size / 18);
    iso.load(animated, size / 32);
    iso.load(items, size / 32);
    iso.load(player, size / 32);
    auto merged = MergedTexture::build({&graphics, &animated, &items, &player});
    World world(8, 8, iso, merged);
    ActionManager input(world);
    input.set(2, 1);
    world.set(2, 2, El::MOVABLE_CRATE_BLANK());
    world.set(2, 3, El::MOVABLE_CRATE_SHADOW_BLANK());
    world.set(2, 4, El::MOVABLE_CRATE_SHADOW_RED());
    auto target = LoadRenderTexture(512,512);
    // At fractional player scales, nearest sampling ties can differ between
    // atlases. During pushes the player uses the same atlas in both paths.
    if (size == 128) compare(world, target);
    else UnloadImage(render(world, target));
    const usize steps = util::cfg_usize("Settings.Timing", "ACTION_STEPS");
    for (usize y = 2; y <= 4; ++y) {
        std::fprintf(stderr, "%.0f px, push to row %zu\n", size, y);
        input.step();
        check(world.is_tile_moving(), "Push did not start");
        for (usize i = 0; i < steps; ++i) {
            compare(world, target);
            check(!world.cache().has_cell(2,1), "Vacated cell retained geometry");
            if (y >= 3) check(world.get(2,y).is_walkable(), "Source shadow vanished during push");
            world.step_transitions();
        }
        check(!world.is_player_moving() && !world.is_tile_moving(), "Push did not finish");
        if (size == 128) compare(world, target);
    }
    check(world.get(2,3).stacked_tiles[0] == 44 && world.get(2,4).stacked_tiles[0] == 40 &&
          world.get(2,5).is_movable(), "Push changed shadow or crate identity");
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

int main() {
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(512,512,"Push regression");
    check(IsWindowReady(), "No graphics context");
    test_pushes(128);
    test_pushes(100);
    CloseWindow();
}
