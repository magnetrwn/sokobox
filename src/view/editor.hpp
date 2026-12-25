#pragma once
#include "puzzle.hpp"
#include <memory>
#include <optional>

namespace audio { class TrackPlayer; }

// Palette IDs after the player start refer to the animated item atlas.
constexpr int first_gem_brush = 56;
constexpr int first_item_brush = first_gem_brush + int(gem_types.size());
constexpr int robot_brush = first_item_brush + int(item_types.size());
inline const Pickup* pickup_brush(int tile) {
    if (tile >= first_gem_brush && tile < first_item_brush)
        return &gem_types[tile - first_gem_brush];
    if (tile >= first_item_brush && tile < first_item_brush + int(item_types.size()))
        return &item_types[tile - first_item_brush];
    return nullptr;
}

class Editor {
    struct Snapshot {
        usize w{}, h{}, x{}, y{};
        std::vector<WorldElement> cells;
    };
    audio::TrackPlayer* music;
    IsometricView& iso;
    MergedTexture& merged;
    std::vector<std::unique_ptr<World>> boards;
    std::vector<Snapshot> history, future;
    std::string directory;
    bool writeB = false;
    usize current = 0;
    Snapshot snapshot() const;
    void restore(const Snapshot& state);
    void checkpoint();

    enum class Page { Board, Settings, Sequencer, Open, Confirm, Delete };
    Page page = Page::Board;
    LevelLibrary library;
    struct Stroke {
        int tile = -1, x = 0, y = 0;
        bool rectangle = false, stacking = false;
        bool changed = false;
        int lastCell = -1;
    };
    struct Bounds {
        int left, top, right, bottom;
        bool empty() const { return left > right || top > bottom; }
    };
    std::optional<Stroke> stroke;
    Bounds selection(int x, int y);
    void apply_brush(int x, int y);
    int brush = 35;
    float zoom = 1;
    f32_2 pan = {};
    bool diamond = true, dirty = false;
    std::string status;
    LevelSet draft;
    int newWidth = 0, newHeight = 0, timeout = 0;
    void palette();
    void preview();
    void settings();
    int first_track() const;
    void sequencer();
    void track_controls(audio::Track& track);
    void playback_controls(const audio::Track& track, float width, float footer);
    audio::Track defaultPreview;
    int selectedTrack = -1, savedDefault = -1;
    uint64_t seek = 0;
    enum class TrackAction { None, Apply, MakeDefault };
    TrackAction pendingTrackAction = TrackAction::None;
    bool refreshTrack = false, scrollToTrack = false;
    std::string trackError;
    void picker();
    void reset_view();
    void select(usize index);
    void new_set();

  public:
    LevelSet set;
    Editor(IsometricView& iso, MergedTexture& merged, audio::TrackPlayer* audio = nullptr);
    bool in_sequencer() const { return page == Page::Sequencer; }
    LevelInfo& level() { return set.levels[current]; }
    World& board() { return *boards[current]; }
    void add_level(usize width, usize height);
    void resize(usize width, usize height);
    void remove_level();
    void paint(usize x, usize y, int tile, bool startStroke = true);
    bool stack(usize x, usize y, int tile, bool startStroke = true);
    void begin_stroke(int x, int y, int tile, bool rectangle, bool stacking);
    void drag_stroke(int x, int y, bool released);
    void undo(bool redo = false);
    void open(const LevelSet& source);
    void save(const std::string& root);
    void notify(const std::string& message) { status = message; }
    enum class Action { None, Home, Test };
    Action draw();
};
