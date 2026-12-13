#include <raylib.h>
#include "atlas.hpp"
#include "isoview.hpp"
#include "world.hpp"
#include "util.hpp"
#include "actionmgr.hpp"
#include "serializer.hpp"

int main() {
    constexpr static auto END = WorldElement::END;
    constexpr static auto SKIP = WorldElement::SKIP;
    
    // [Settings.Window]
    const f32 WINDOW_W = util::cfg_f32("Settings.Window", "WINDOW_W");
    const f32 WINDOW_H = util::cfg_f32("Settings.Window", "WINDOW_H");
    const usize WINDOW_FPS = util::cfg_usize("Settings.Window", "WINDOW_FPS");
    const bool WINDOW_VSYNC = util::cfg_bool("Settings.Window", "WINDOW_VSYNC");

    // [Resources.Atlases]
    const std::string GRAPHICS = (util::cfg_string("Resources.Atlases", "GRAPHICS"));
    const std::string A_ITEMS = (util::cfg_string("Resources.Atlases", "A_ITEMS"));
    const std::string S_ITEMS = (util::cfg_string("Resources.Atlases", "S_ITEMS"));
    const std::string PLAYER = (util::cfg_string("Resources.Atlases", "PLAYER"));
    const f32 GRAPHICS_SZ = util::cfg_f32("Resources.Atlases", "GRAPHICS_SZ");
    const f32 A_ITEMS_SZ = util::cfg_f32("Resources.Atlases", "A_ITEMS_SZ");
    const f32 S_ITEMS_SZ = util::cfg_f32("Resources.Atlases", "S_ITEMS_SZ");
    const f32 PLAYER_SZ = util::cfg_f32("Resources.Atlases", "PLAYER_SZ");

    // [Settings.Isometric]
    const f32 TILES_SCALE = util::cfg_f32("Settings.Isometric", "TILES_SCALE");
    const bool TEXTURE_FILTER_LINEAR = util::cfg_bool("Settings.Isometric", "TEXTURE_FILTER_LINEAR");

    // [Settings.Timing]
    const f32 LOOP_ANIMATION_STEP_TRIG = util::cfg_f32("Settings.Timing", "LOOP_ANIMATION_STEP_TRIG");
    const f32 LOOP_TRANSITION_STEP_TRIG = util::cfg_f32("Settings.Timing", "LOOP_TRANSITION_STEP_TRIG");

    // [Settings.Camera]
    const f32 CAMERA_PAN_RESET_DELAY = util::cfg_f32("Settings.Camera", "CAMERA_PAN_RESET_DELAY");

    const usize LEVEL_W = 250;
    const usize LEVEL_H = 250;

    SetTargetFPS(WINDOW_FPS);
    if (WINDOW_VSYNC)
        SetConfigFlags(FLAG_VSYNC_HINT);
    InitWindow(WINDOW_W, WINDOW_H, "~Sokobox~");

    {

    Atlas atlas_graphics(GRAPHICS.c_str(), GRAPHICS_SZ);
    Atlas atlas_animated(A_ITEMS.c_str(), A_ITEMS_SZ);
    Atlas atlas_static(S_ITEMS.c_str(), S_ITEMS_SZ);
    Atlas atlas_player(PLAYER.c_str(), PLAYER_SZ);

    // NOTE (TODO 4.1): optional bilinear filtering for a softer look; point
    // filtering (default) keeps the crisp pixel-art edges.
    if (TEXTURE_FILTER_LINEAR) {
        atlas_graphics.set_filter(TEXTURE_FILTER_BILINEAR);
        atlas_animated.set_filter(TEXTURE_FILTER_BILINEAR);
        atlas_static.set_filter(TEXTURE_FILTER_BILINEAR);
        atlas_player.set_filter(TEXTURE_FILTER_BILINEAR);
    }

    IsometricView isometric(f32_2{ WINDOW_W, WINDOW_H }, f32_2{ WINDOW_W / 2, TILES_SCALE / 4 });
    isometric.load(atlas_graphics, TILES_SCALE / GRAPHICS_SZ);
    isometric.load(atlas_animated, TILES_SCALE / A_ITEMS_SZ);
    isometric.load(atlas_static, TILES_SCALE / S_ITEMS_SZ);
    isometric.load(atlas_player, TILES_SCALE / PLAYER_SZ);

    // Build the merged texture (TODO 3.2): all atlases in a single row.
    MergedTexture merged;
    {
        std::vector<const Atlas*> atlas_ptrs = { &atlas_graphics, &atlas_animated, &atlas_static, &atlas_player };
        merged = MergedTexture::build(atlas_ptrs);
        if (TEXTURE_FILTER_LINEAR) SetTextureFilter(merged.tex, TEXTURE_FILTER_BILINEAR);
    }

    World world(LEVEL_W, LEVEL_H, isometric, merged);

    ActionManager player_in(world);

    // Edge boxes
    // for (usize x = 0; x < LEVEL_W; ++x)
    //     for (usize y = 0; y < LEVEL_H; ++y)
    //         if (x == 0 or x == LEVEL_W - 1 or y == 0 or y == LEVEL_H - 1)
    //             world.set(x, y, El(0, util::randi(0, 11)));

    // Edge boxes (small borders)
    for (usize x = 0; x < LEVEL_W; ++x)
        world.set(x, 0, El(0, 22));
    for (usize y = 0; y < LEVEL_H; ++y)
        world.set(0, y, El(0, 23));
    for (usize x = 0; x < LEVEL_W; ++x)
        world.set(x, LEVEL_H - 1, El(0, 28));
    for (usize y = 0; y < LEVEL_H; ++y)
        world.set(LEVEL_W - 1, y, El(0, 29));
    world.set(0, 0, El(0, 24));
    world.set(0, LEVEL_H - 1, El(0, 30));
    world.set(LEVEL_W - 1, 0, El(0, 31));
    world.set(LEVEL_W - 1, LEVEL_H - 1, El(0, 25));
    
    // Crates
    /*world.set(4, 2, El(0, 15));
    world.set(4, 3, El(0, 15));
    world.set(6, 5, El(0, 15));

    // Tall box on top of crate
    world.set(5, 6, El(0, { 15, 19, SKIP, 14, END }));

    // Stack of boxes
    world.set(1, 7, El(0, { 9, 19, 9, 7, END }));

    // Angled boxes
    world.set(6, 6, El(0, 10));
    world.set(1, 4, El(0, 11));

    // Opened boxes
    world.set(1, 1, El(0, 24));
    world.set(1, 3, El(0, 24));
    world.set(8, 2, El(0, 24));

    // Animated objects
    world.set(7, 1, El(1, 8, 6));
    world.set(3, 5, El(1, 112, 8));
    world.set(7, 7, El(1, 72, 8));*/

    // Generate random level
    for (usize i = LEVEL_W + 1; i < LEVEL_W * LEVEL_H - LEVEL_W - 1; ++i) {
        i32 rnd = util::randi(0, 5);
        if (rnd != 0 or i % LEVEL_W == 0 or i % LEVEL_W == LEVEL_W - 1)
            continue;

        if (i % 6 == 0) {
            world.set(i % LEVEL_W, i / LEVEL_W, El(0, 8));
            continue;
        }
        
        rnd = util::randi(-1, 24);
        if (rnd != -1 and rnd != 19 and rnd != 14) {
            world.set(i % LEVEL_W, i / LEVEL_W, El(0, rnd));
            continue;
        }

        if (rnd == 14 or rnd == 19) {
            world.set(i % LEVEL_W, i / LEVEL_W, El({ 0, 0, 0 }, { 19, SKIP, 14, END }));
            continue;
        }

        rnd = util::randi(-1, 6);
        switch(rnd) {
            case 0: world.set(i % LEVEL_W, i / LEVEL_W, El(1, 8, 6)); break;
            case 1: world.set(i % LEVEL_W, i / LEVEL_W, El(1, 112, 8)); break;
            case 2: world.set(i % LEVEL_W, i / LEVEL_W, El(1, 72, 8)); break;
            case 3: world.set(i % LEVEL_W, i / LEVEL_W, El({ 0, 0, 0, 0 }, { 15, 19, SKIP, 14, END })); break;
            case 4: world.set(i % LEVEL_W, i / LEVEL_W, El({ 0, 0, 0, 0 }, { 9, 0, 9, 7, END })); break;
            default: world.set(i % LEVEL_W, i / LEVEL_W, El(0, util::randi(35, 54))); break;
        }
    }

    // WorldSerializer::load("level1.bin", world);

    player_in.set(5, 7);
    world.set(5, 8, El(0, 39));
    world.set(5, 9, El(0, 44));
    isometric.set_camera({ 5, 7 });

    f64 anim_step_time = 0.0f;
    f64 anim_step_delay = LOOP_ANIMATION_STEP_TRIG;

    f64 tran_step_time = 0.0f;
    f64 tran_step_delay = LOOP_TRANSITION_STEP_TRIG;

    f64 camera_pan_reset_time = -CAMERA_PAN_RESET_DELAY;
    f64 camera_pan_reset_delay = CAMERA_PAN_RESET_DELAY;

    while (!WindowShouldClose()) {
        player_in.step();

        BeginDrawing();
        // ClearBackground(Color{ 0x27, 0x28, 0x22, 0xff });
        ClearBackground(Color{ 0x3a, 0x44, 0x66, 0xff });

        // NOTE (TODO 6.1): lightweight per-frame profiling of the world draw pass.
        const f64 draw_time_start = GetTime();
        world.draw();
        const f64 draw_ms = (GetTime() - draw_time_start) * 1000.0;

        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT))
            camera_pan_reset_time = -CAMERA_PAN_RESET_DELAY;

        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            camera_pan_reset_time = GetTime();
            // TODO: add sensitivity config option
            // NOTE (TODO 1.4): panning goes through the camera only, so the next
            // step_camera() recenter (Bresenham-quantized) applies it to the scene.
            isometric.update_camera({ (0.4f * GetMouseDelta().x + GetMouseDelta().y) * -0.04f, (GetMouseDelta().y - 0.4f * GetMouseDelta().x) * -0.04f }, 0);
        } else if (GetTime() > camera_pan_reset_time + camera_pan_reset_delay) {
            // NOTE: the target must move monotonically. Targeting the stair-stepped
            // transition position (old TODO 1.2) made the exponential camera ease pulse
            // at the transition step frequency (~20 Hz), which read as tile shivering.
            // Targeting the destination cell keeps the ease smooth and matches the
            // reference framing (camera leads the sprite, player stays near center).
            isometric.target_camera({ static_cast<f32>(player_in.get_x()), static_cast<f32>(player_in.get_y()) });
        }

        isometric.step_camera(GetFrameTime(), 0);

        if (GetMouseWheelMove()*GetMouseWheelMove() > 0.01f)
            isometric.update_scale(1.0f + GetMouseWheelMove() * 0.1f, 0);

        if (IsKeyPressed(KEY_F9))
            world.toggle_batch_statics();

        if (GetTime() > anim_step_time + anim_step_delay * (IsKeyDown(KEY_LEFT_SHIFT) ? 0.5f : 1.0f)) {
            anim_step_time = GetTime();
            world.step_animations();
        }

        if (GetTime() > tran_step_time + tran_step_delay * (IsKeyDown(KEY_LEFT_SHIFT) ? 0.5f : 1.0f)) {
            tran_step_time = GetTime();
            world.step_transitions();
        }

        DrawText(std::to_string(GetFPS()).c_str(), 10, 10, 18, RAYWHITE);
        {
            char draw_ms_buf[64];
            snprintf(draw_ms_buf, sizeof(draw_ms_buf), "world.draw: %.2f ms", draw_ms);
            DrawText(draw_ms_buf, 10, 34, 18, RAYWHITE);
        }
        if (world.batch_statics_debug())
            DrawText("F9: statics via batch (old path)", 10, 58, 18, YELLOW);
        // DrawText("Move with arrow keys, use right shift to speed up,", WINDOW_W - 540, 18, 20, RAYWHITE);
        // DrawText("use the mouse to move and scroll to zoom.", WINDOW_W - 540, 38, 20, RAYWHITE);
        // DrawText("You can push crates, but not cardboard boxes!", WINDOW_W - 540, 58 + 6, 20, RAYWHITE);
        
        EndDrawing();
    }

    }

    CloseWindow();
    return 0;
}

        // ((x + 1) ^ (y + a) ^ (y * x * (3 + a))) % 15
