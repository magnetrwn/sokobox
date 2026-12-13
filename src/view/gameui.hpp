#pragma once
#include "puzzle.hpp"

enum class Screen { Main, Levels, Options, Play };
enum class Command { None, Browse, Load, Exit, Home, Options, Restart, Next };

class GameUI {
    const Atlas& graphics;
    Command home();
    Command options();
    Command levels(const LevelLibrary& library);
    Command hud(const Puzzle& puzzle);

  public:
    explicit GameUI(const Atlas& graphics);
    ~GameUI();
    Screen screen = Screen::Main;
    bool follow = true, stats = false, hint = false;
    usize setIndex = 0, levelIndex = 0;
    std::string error;
    Command draw(const LevelLibrary& library, const Puzzle* puzzle);
};
