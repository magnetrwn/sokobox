#include <raylib.h>
#include "atlas.hpp"
#include "isoview.hpp"
#include "world.hpp"
#include "util.hpp"
#include "actionmgr.hpp"
#include "gameui.hpp"
#include "theme.hpp"
#include "checkerfloor.hpp"
#include "zoom.hpp"
#include <memory>

// Keep a small puzzle fully visible between the bars. Follow the player
// when a board or the chosen zoom exceeds the viewport.
static float fit_scale(const LevelInfo& level, float tile) {
    float span = float(level.width + level.height);
    return std::min((GetScreenWidth() - 48) * 2.f / span, (GetScreenHeight() - 174) * 4.f / (span + 2)) /
           tile;
}

static f32_2 focus(const Puzzle& game, float zoom, float tile) {
    if (zoom <= fit_scale(game.info, tile))
        return {(game.info.width - 1) * 0.5f, (game.info.height - 1) * 0.5f};
    return {float(game.player.get_x()), float(game.player.get_y())};
}

int main() {
    // Resolve settings, levels and sprites beside the executable even when
    // launched from a shortcut or another working directory.
    ChangeDirectory(GetApplicationDirectory());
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

    if (!(LOOP_TRANSITION_STEP_TRIG > 0) || !(LOOP_ANIMATION_STEP_TRIG > 0))
        throw std::runtime_error("Timing intervals must be positive");

    // [Settings.Camera]
    const f32 CAMERA_PAN_RESET_DELAY = util::cfg_f32("Settings.Camera", "CAMERA_PAN_RESET_DELAY");

    if (WINDOW_VSYNC)
        SetConfigFlags(FLAG_VSYNC_HINT);
    InitWindow(WINDOW_W, WINDOW_H, "~Sokobox~");
    SetTargetFPS(WINDOW_FPS);
    SetExitKey(KEY_NULL);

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

        IsometricView isometric(f32_2{WINDOW_W, WINDOW_H}, f32_2{WINDOW_W / 2, TILES_SCALE / 4});
        isometric.load(atlas_graphics, TILES_SCALE / GRAPHICS_SZ);
        isometric.load(atlas_animated, TILES_SCALE / A_ITEMS_SZ);
        isometric.load(atlas_static, TILES_SCALE / S_ITEMS_SZ);
        isometric.load(atlas_player, TILES_SCALE / PLAYER_SZ);

        // Build the merged texture (TODO 3.2): all atlases in a single row.
        MergedTexture merged;
        {
            std::vector<const Atlas*> atlas_ptrs = {&atlas_graphics, &atlas_animated, &atlas_static,
                                                    &atlas_player};
            merged = MergedTexture::build(atlas_ptrs);
            if (TEXTURE_FILTER_LINEAR)
                SetTextureFilter(merged.tex, TEXTURE_FILTER_BILINEAR);
        }

        Editor editor(isometric, merged);
        CheckerFloor floor(theme::skin.darkFloor, theme::skin.lightFloor);
        GameUI ui(isometric, editor);
        LevelLibrary library;
        std::unique_ptr<Puzzle> puzzle;
        double animation = 0, pan = 0;
        float zoom = 1;
        constexpr float top_bar = 65.f;
        const float max_zoom = std::min(2.25f, (WINDOW_H / 2 - top_bar) / TILES_SCALE);
        bool quit = false, dragging = false;
        while (!quit && !WindowShouldClose()) {
            BeginDrawing();
            ClearBackground(theme::skin.background);
            if (ui.screen == Screen::Play) {
                Puzzle& game = *puzzle;
                const float dt = GetFrameTime();
                const bool running = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
                if (!game.solved && !game.expired) {
                    game.elapsed += dt;
                    if (game.info.timeout && game.elapsed >= game.info.timeout) {
                        game.elapsed = game.info.timeout;
                        game.expired = true;
                    }
                    animation += dt * (running ? 2 : 1);
                    if (animation >= LOOP_ANIMATION_STEP_TRIG) {
                        game.world.step_animations();
                        animation = 0;
                    }
                    game.advance(dt, LOOP_TRANSITION_STEP_TRIG, running);
                }

                const bool overBoard = GetMouseY() > top_bar && GetMouseY() < WINDOW_H - (ui.hint ? 136 : 67) &&
                                       !game.solved && !game.expired;
                const float wheel = overBoard ? GetMouseWheelMove() : 0.f;
                if (wheel != 0) {
                    const float next = wheel_zoom(zoom, wheel, 1.1f, 0.4f, max_zoom);
                    if (next != zoom) {
                        isometric.update_scale(next / zoom, 0);
                        zoom = next;
                    }
                }
                const f32_2 center = focus(game, zoom, TILES_SCALE);
                bool following = false;
                if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
                    dragging = overBoard;
                if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT))
                    dragging = false;
                if (dragging) {
                    pan = CAMERA_PAN_RESET_DELAY;
                    auto delta = GetMouseDelta();
                    isometric.update_camera(
                        {(0.4f * delta.x + delta.y) * -0.04f, (delta.y - 0.4f * delta.x) * -0.04f}, 0);
                } else if (overBoard && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
                    isometric.set_camera(center);
                    pan = 0;
                } else if (ui.follow && (pan -= dt) <= 0) {
                    isometric.target_camera(center);
                    following = zoom > fit_scale(game.info, TILES_SCALE);
                }
                const float speed = game.player.tiles_per_tick() * (running ? 2.f : 1.f) / LOOP_TRANSITION_STEP_TRIG;
                isometric.step_camera(dt, 0, following ? speed : 0.f, top_bar);
                if (IsKeyPressed(KEY_F9))
                    game.world.toggle_batch_statics();
                floor.set_colors(theme::skin.darkFloor, theme::skin.lightFloor);
                floor.draw(isometric, game.world.width(), game.world.height());
                game.world.draw();
            }

            Command command = ui.draw(library, puzzle.get());
            EndDrawing();
            if (command == Command::Next) {
                auto& levels = library.sets[ui.setIndex].levels;
                do {
                    ++ui.levelIndex;
                } while (ui.levelIndex < levels.size() && !levels[ui.levelIndex].playable());
                command = ui.levelIndex < levels.size() ? Command::Load : Command::Browse;
            }
            switch (command) {
            case Command::Exit:
                quit = true;
                break;
            case Command::Home:
                puzzle.reset();
                ui.screen = Screen::Main;
                break;
            case Command::Edit:
                puzzle.reset();
                ui.testing = false;
                ui.screen = Screen::Edit;
                break;
            case Command::Options:
                ui.screen = Screen::Options;
                break;
            case Command::Browse:
                puzzle.reset();
                library.scan(LevelLibrary::root());
                ui.error.clear();
                ui.screen = Screen::Levels;
                break;
            case Command::Test:
                ui.testing = true;
                // fall through
            case Command::Restart:
            case Command::Load:
                try {
                    auto info =
                        ui.testing ? editor.level() : library.sets.at(ui.setIndex).levels.at(ui.levelIndex);
                    if (ui.testing)
                        info.valid = true;
                    puzzle.reset(new Puzzle(info, isometric, merged, ui.testing ? &editor.board() : nullptr));
                    float next = std::min(1.f, fit_scale(info, TILES_SCALE));
                    if (next < 0.65f)
                        next = 1;
                    isometric.set_camera(focus(*puzzle, next, TILES_SCALE));
                    isometric.update_scale(next / zoom, 0);
                    zoom = next;
                    animation = pan = 0;
                    dragging = ui.hint = false;
                    ui.screen = Screen::Play;
                } catch (const std::exception& e) {
                    if (ui.testing) {
                        ui.testing = false;
                        editor.notify(e.what());
                        ui.screen = Screen::Edit;
                        break;
                    }
                    ui.error = e.what();
                    ui.screen = Screen::Levels;
                }
                break;
            default:
                break;
            }
        }
    }
    CloseWindow();
    return 0;
}
