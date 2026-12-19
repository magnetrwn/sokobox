#pragma once
#include "menuscene.hpp"
#include "editor.hpp"

enum class Screen { Main, Levels, Options, Play, Edit };
enum class Command { None, Browse, Load, Exit, Home, Options, Restart, Undo, Next, Edit, Test };

class GameUI {
    const IsometricView& view;
    MenuScene scene;
    Editor& editor;
    bool huesChanged = false, saveFailed = false;
    Command home();
    Command options();
    Command levels(const LevelLibrary& library);
    Command hud(const Puzzle& puzzle);

  public:
    explicit GameUI(const IsometricView& iso, Editor& editor);
    ~GameUI();
    Screen screen = Screen::Main;
    MovementLayout layout = MovementLayout::WASD;
    bool testing = false;
    bool follow = true, stats = false, hint = false;
    usize setIndex = 0, levelIndex = 0;
    std::string error;
    Command draw(const LevelLibrary& library, const Puzzle* puzzle);
};
