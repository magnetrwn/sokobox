#pragma once
#include "menuscene.hpp"
#include "editor.hpp"

enum class Screen { Main, Levels, Options, Play, Edit };
enum class Command { None, Browse, Load, Watch, SaveReplay, Exit, Home, Options, Restart, Undo, Next, Edit, Test };

class GameUI {
    const IsometricView& view;
    MenuScene scene;
    Editor& editor;
    bool cleanFont = false;
    bool huesChanged = false, saveFailed = false;
    Command home();
    Command options();
    Command replay_rows();
    Command levels(const LevelLibrary& library);
    Command hud(const Puzzle& puzzle);

  public:
    explicit GameUI(const IsometricView& iso, Editor& editor);
    ~GameUI();
    Screen screen = Screen::Main;
    int globalTrack = -1;
    bool musicEnabled = true, sfxEnabled = true;
    StepMode stepMode = StepMode::Free;
    MovementLayout layout = MovementLayout::WASD;
    ReplayLibrary replays;
    usize replayIndex = 0;
    bool replayTab = false, replaySaved = false, paused = false;
    int playbackSpeed = 1;
    bool testing = false;
    bool follow = true, stats = false, hint = false;
    usize setIndex = 0, levelIndex = 0;
    std::string error;
    Command draw(const LevelLibrary& library, const Puzzle* puzzle);
};
