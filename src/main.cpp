#include <raylib.h>
#include "audio/audiomanager.hpp"
#include "atlas.hpp"
#include "isoview.hpp"
#include "world.hpp"
#include "util.hpp"
#include "actionmgr.hpp"
#include "gameui.hpp"
#include "serializer.hpp"
#include "theme.hpp"
#include "checkerfloor.hpp"
#include "zoom.hpp"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <imgui.h>
#include <filesystem>
#endif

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

// Own the whole session across animation frames, including browser callbacks.
struct Game {
    const float WINDOW_W, WINDOW_H;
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

    Atlas atlas_graphics{GRAPHICS.c_str(), GRAPHICS_SZ};
    Atlas atlas_animated{A_ITEMS.c_str(), A_ITEMS_SZ};
    Atlas atlas_static{S_ITEMS.c_str(), S_ITEMS_SZ};
    Atlas atlas_player{PLAYER.c_str(), PLAYER_SZ};
    IsometricView isometric{{WINDOW_W, WINDOW_H}, {WINDOW_W / 2, TILES_SCALE / 4}};
    MergedTexture merged = MergedTexture::build({&atlas_graphics, &atlas_animated, &atlas_static, &atlas_player});
#ifdef __EMSCRIPTEN__
    Editor editor{isometric, merged};
#else
    audio::AudioManager music;
    Editor editor{isometric, merged, &music};
#endif
    CheckerFloor floor{theme::skin.darkFloor, theme::skin.lightFloor};
    GameUI ui{isometric, editor};
    LevelLibrary library;
    std::unique_ptr<Puzzle> puzzle;
    double animation = 0, pan = 0;
    float zoom = 1;
    static constexpr float top_bar = 65.f;
    const float max_zoom = std::min(2.25f, (WINDOW_H / 2 - top_bar) / TILES_SCALE);
    bool quit = false, dragging = false;

    Game(float width, float height) : WINDOW_W(width), WINDOW_H(height) {
        if (!(LOOP_TRANSITION_STEP_TRIG > 0) || !(LOOP_ANIMATION_STEP_TRIG > 0))
            throw std::runtime_error("Timing intervals must be positive");
        if (TEXTURE_FILTER_LINEAR) {
            for (auto* atlas : {&atlas_graphics, &atlas_animated, &atlas_static, &atlas_player})
                atlas->set_filter(TEXTURE_FILTER_BILINEAR);
            SetTextureFilter(merged.tex, TEXTURE_FILTER_BILINEAR);
        }
        isometric.load(atlas_graphics, TILES_SCALE / GRAPHICS_SZ);
        isometric.load(atlas_animated, TILES_SCALE / A_ITEMS_SZ);
        isometric.load(atlas_static, TILES_SCALE / S_ITEMS_SZ);
        isometric.load(atlas_player, TILES_SCALE / PLAYER_SZ);
    }

    void start_music(const LevelSet& set, const LevelInfo& level) {
#ifndef __EMSCRIPTEN__
        music.stop();
        auto it = set.tracks.find(level.track);
        if (it == set.tracks.end())
            return;
        try {
            music.play(audio::Bytebeat(it->second), it->second);
        } catch (const std::invalid_argument& e) {
            TraceLog(LOG_WARNING, "Skipping track: %s", e.what());
        }
#endif
    }

    std::unique_ptr<Puzzle> load_replay() {
        auto replay = Replay::read(ui.replays.entries.at(ui.replayIndex).path);
        // Prefer the original location, then allow renamed/reordered and imported copies.
        World board(0, 0, isometric, merged);
        for (bool exact : {true, false}) {
            for (const auto& set : library.sets) {
                for (const auto& level : set.levels) {
                    if (!level.playable() || exact != (set.name == replay.info.set && level.id == replay.info.id))
                        continue;
                    try {
                        WorldSerializer::load(level.path, board);
                    } catch (const std::exception&) {
                        continue; // An unrelated missing board must not block other matches.
                    }
                    if (Replay::fingerprint(level, board) == replay.info.fingerprint) {
                        auto game = std::make_unique<Puzzle>(level, isometric, merged, &board, std::move(replay));
                        start_music(set, level);
                        return game;
                    }
                }
            }
        }
        throw std::runtime_error("Original level missing or changed. Install the matching levelset.");
    }

    void frame() {
#ifdef __EMSCRIPTEN__
        // Keep the board and input in logical coordinates while rendering at display density.
        const int pixels = EM_ASM_INT({ return Module.fitCanvas($0, $1); }, int(WINDOW_W), int(WINDOW_H));
        const float scale = pixels / WINDOW_W;
        rlViewport(0, 0, pixels, int(roundf(WINDOW_H * scale)));
        ImGui::GetIO().DisplayFramebufferScale = {scale, scale};
#endif
#ifndef __EMSCRIPTEN__
        if (ui.screen == Screen::Play)
            music.pause(ui.paused);
        music.update();
#endif
        BeginDrawing();
        ClearBackground(theme::skin.background);
        if (ui.screen == Screen::Play) {
            Puzzle& game = *puzzle;
            const float dt = GetFrameTime();
            if (!game.finished() && !ui.paused) {
                const float delta = dt * ui.playbackSpeed;
                try {
                    game.advance(delta, LOOP_TRANSITION_STEP_TRIG, IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT));
                } catch (const std::exception& e) {
                    if (!game.watching()) throw;
                    ui.error = e.what();
                    puzzle.reset();
                    ui.screen = Screen::Levels;
#ifndef __EMSCRIPTEN__
                    music.stop();
#endif
                    EndDrawing();
                    return;
                }
                const bool running = game.running();
                animation += delta * (running ? 2 : 1);
                if (animation >= LOOP_ANIMATION_STEP_TRIG) {
                    game.world.step_animations();
                    animation = 0;
                }
            }

            const bool overBoard = GetMouseY() > top_bar && GetMouseY() < WINDOW_H - (ui.hint ? 136 : 67) &&
                                   !game.finished();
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
            const float speed = game.player.tiles_per_tick() * (game.running() ? 2.f : 1.f) / game.tick_seconds();
            isometric.step_camera(dt, 0, following ? speed * ui.playbackSpeed : 0.f, top_bar);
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
        case Command::SaveReplay:
            try {
                const auto& set = ui.testing ? editor.set : library.sets.at(ui.setIndex);
                puzzle->completed_replay(set.name).save();
                ui.replaySaved = true;
                ui.error.clear();
            } catch (const std::exception& e) {
                ui.error = e.what();
            }
            break;
        case Command::Undo:
            ui.replaySaved = false;
            ui.error.clear();
            puzzle->undo();
            break;
        case Command::Exit:
            quit = true;
            break;
        case Command::Home:
            puzzle.reset();
            ui.screen = Screen::Main;
            break;
        case Command::Edit:
#ifndef __EMSCRIPTEN__
            music.stop();
#endif
            puzzle.reset();
            ui.testing = false;
            ui.screen = Screen::Edit;
            break;
        case Command::Options:
            ui.screen = Screen::Options;
            break;
        case Command::Browse:
            ui.replayTab = puzzle && puzzle->watching();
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
        case Command::Watch:
            try {
                if (command == Command::Watch || (command == Command::Restart && puzzle && puzzle->watching())) {
                    puzzle = load_replay();
                } else {
                    auto info = ui.testing ? editor.level() : library.sets.at(ui.setIndex).levels.at(ui.levelIndex);
                    if (ui.testing) info.valid = true;
                    puzzle = std::make_unique<Puzzle>(info, isometric, merged, ui.testing ? &editor.board() : nullptr);
                    puzzle->player.layout = ui.layout;
                    start_music(ui.testing ? editor.set : library.sets.at(ui.setIndex), info);
                }
                ui.error.clear();
                ui.paused = ui.replaySaved = false;
                ui.playbackSpeed = 1;
                float next = std::min(1.f, fit_scale(puzzle->info, TILES_SCALE));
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
                puzzle.reset();
                ui.error = e.what();
                ui.screen = Screen::Levels;
            }
            break;
        default:
            break;
        }
#ifndef __EMSCRIPTEN__
        if (ui.screen != Screen::Play && ui.screen != Screen::Edit)
            music.stop();
#endif
    }
};

#ifdef __EMSCRIPTEN__
static Game& web_game() {
    static Game game(GetScreenWidth(), GetScreenHeight());
    return game;
}

extern "C" EMSCRIPTEN_KEEPALIVE const char* import_replay() {
    static std::string error;
    try {
        Replay::read("/import/replay.sbr").save();
        return nullptr;
    } catch (const std::exception& e) {
        error = e.what();
        return error.c_str();
    }
}

// The browser unpacks a single set into scratch space. Use the same parser,
// board validation and save transaction as the editor, without changing its draft.
extern "C" EMSCRIPTEN_KEEPALIVE const char* import_levelset() {
    static std::string error;
    try {
        auto set = LevelSet::read("/import");
        usize remaining = 1048576;
        for (const auto& level : set.levels) {
            if (level.width * level.height > remaining)
                throw std::runtime_error("This set is too large to import.");
            remaining -= level.width * level.height;
        }
        auto& game = web_game();
        Editor copy(game.isometric, game.merged);
        copy.open(set);
        copy.set.name = set.name;
        copy.save(LevelLibrary::root());
        return nullptr;
    } catch (const std::exception& e) {
        error = e.what();
        return error.c_str();
    }
}
#endif

static void report_failure(const std::exception& error) {
    std::fprintf(stderr, "Sokobox: %s\n", error.what());
#ifdef __EMSCRIPTEN__
    EM_ASM({ Module.showError(UTF8ToString($0)); }, error.what());
#endif
}

static void run_game() {
#ifdef __EMSCRIPTEN__
    // IDBFS has finished restoring user files before main runs.
    if (!FileExists(SETTINGS_FILE))
        std::filesystem::copy_file("/sokobox.ini", SETTINGS_FILE);
#else
    ChangeDirectory(GetApplicationDirectory());
#endif
    const auto width = util::cfg_f32("Settings.Window", "WINDOW_W");
    const auto height = util::cfg_f32("Settings.Window", "WINDOW_H");
    if (util::cfg_bool("Settings.Window", "WINDOW_VSYNC"))
        SetConfigFlags(FLAG_VSYNC_HINT);
    InitWindow(width, height, "~Sokobox~");
    SetExitKey(KEY_NULL);

#ifdef __EMSCRIPTEN__
    web_game();
    EM_ASM({ Module.ready(); });
    // Browser frames run after the startup call has unwound.
    emscripten_set_main_loop([] {
        try {
            web_game().frame();
        } catch (const std::exception& error) {
            emscripten_cancel_main_loop();
            report_failure(error);
        }
    }, 0, true);
#else
    SetTargetFPS(util::cfg_usize("Settings.Window", "WINDOW_FPS"));
    {
        Game game(width, height);
        while (!game.quit && !WindowShouldClose())
            game.frame();
    }
    CloseWindow();
#endif
}

int main() {
    try {
        run_game();
    } catch (const std::exception& error) {
        report_failure(error);
        if (IsWindowReady())
            CloseWindow();
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
