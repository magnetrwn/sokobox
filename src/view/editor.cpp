#include "editor.hpp"
#include "serializer.hpp"
#include "browser.hpp"
#include <filesystem>
#include <cstdio>

Editor::Editor(IsometricView& view, MergedTexture& atlas, audio::TrackPlayer* audio)
    : music(audio), iso(view), merged(atlas) {
    new_set();
}

void Editor::new_set() {
    directory.clear();
    writeB = false;
    boards.clear();
    set = LevelSet{};
    set.name = "My puzzles";
    add_level(9, 7);
    dirty = false;
    status = "Choose a block, then click the board.";
}

void Editor::reset_view() {
    zoom = 1;
    pan = {};
    stroke.reset();
}

void Editor::select(usize index) {
    current = index;
    history.clear();
    future.clear();
    reset_view();
    page = Page::Board;
    status.clear();
}

void Editor::add_level(usize width, usize height) {
    usize id = boards.size();
    LevelInfo info{};
    info.id = id;
    info.type = "box";
    info.name = "Puzzle " + std::to_string(id + 1);
    info.width = width;
    info.height = height;
    info.x = width / 2;
    info.y = height / 2;
    info.valid = true;
    set.levels.push_back(info);
    boards.emplace_back(new World(width, height, iso, merged));
    select(id);
    dirty = true;
}

void Editor::remove_level() {
    if (boards.size() <= 1)
        return;
    boards.erase(boards.begin() + current);
    set.levels.erase(set.levels.begin() + current);
    for (usize i = current; i < boards.size(); ++i)
        set.levels[i].id = i;
    select(std::min(current, boards.size() - 1));
    dirty = true;
}

Editor::Snapshot Editor::snapshot() const {
    const auto& info = set.levels[current];
    const auto& world = *boards[current];
    return {info.width, info.height, info.x, info.y,
            std::vector<WorldElement>(world.data(), world.data() + world.size())};
}

void Editor::checkpoint() {
    // Limit both the number of strokes and memory for large imported boards.
    usize bytes = 0;
    history.push_back(snapshot());
    for (usize i = history.size(); i > 0; --i) {
        bytes += history[i - 1].cells.size() * sizeof(WorldElement);
        if (bytes > 32 * 1024 * 1024 || history.size() - i >= 50) {
            history.erase(history.begin(), history.begin() + i);
            break;
        }
    }
    future.clear();
    status.clear();
    dirty = true;
}

void Editor::restore(const Snapshot& state) {
    auto& l = level();
    if (l.width != state.w || l.height != state.h)
        reset_view();
    l.width = state.w;
    l.height = state.h;
    l.x = state.x;
    l.y = state.y;
    boards[current].reset(new World(state.w, state.h, iso, merged));
    std::copy(state.cells.begin(), state.cells.end(), board().data());
    dirty = true;
    status.clear();
}

void Editor::undo(bool redo) {
    stroke.reset();
    auto& from = redo ? future : history;
    auto& to = redo ? history : future;
    if (from.empty())
        return;
    to.push_back(snapshot());
    restore(from.back());
    from.pop_back();
}

void Editor::resize(usize width, usize height) {
    if (!width || !height || width > 1048576 / height)
        throw std::runtime_error("Invalid board size");
    auto& l = level();
    if (l.width == width && l.height == height)
        return;
    checkpoint();
    std::unique_ptr<World> resized(new World(width, height, iso, merged));
    for (usize y = 0; y < std::min(height, l.height); ++y)
        std::copy_n(board().data() + y * l.width, std::min(width, l.width), resized->data() + y * width);
    boards[current].swap(resized);
    l.width = width;
    l.height = height;
    if (board().is_oob(l.x, l.y))
        l.x = l.y = USIZEMAX;
    reset_view();
}

static WorldElement brush_cell(int tile) {
    if (tile == robot_brush)
        return El::ROBOT_IDLE();
    if (auto pickup = pickup_brush(tile)) {
        WorldElement item = El(Pickup::atlas, pickup->sprite(), Pickup::frames);
        item.randomize_item_frames();
        return item;
    }
    return El(0, tile);
}

void Editor::begin_stroke(int x, int y, int tile, bool rectangle, bool stacking) {
    stroke = Stroke{tile, x, y, rectangle, stacking};
    drag_stroke(x, y, false);
}

Editor::Bounds Editor::selection(int x, int y) {
    // Intersect after sorting the corners. Clamping both corners independently
    // would paint a border cell for a drag entirely outside the board.
    Bounds area{std::max(0, std::min(stroke->x, x)), std::max(0, std::min(stroke->y, y)),
                std::min(int(level().width) - 1, std::max(stroke->x, x)),
                std::min(int(level().height) - 1, std::max(stroke->y, y))};
    // A level has one spawn. Don't clear every obstacle along the way.
    if (stroke->tile == 55 && !area.empty()) {
        area.left = area.right = std::clamp(x, area.left, area.right);
        area.top = area.bottom = std::clamp(y, area.top, area.bottom);
    }
    return area;
}

void Editor::apply_brush(int x, int y) {
    auto& s = *stroke;
    if (s.stacking) {
        if (stack(x, y, s.tile, !s.changed))
            s.changed = true;
    } else if (s.tile == WorldElement::SKIP) {
        status = "Shift + left click to add a spacer.";
    } else {
        paint(x, y, s.tile, !s.changed);
        s.changed = true;
    }
}

void Editor::drag_stroke(int x, int y, bool released) {
    if (!stroke)
        return;
    auto& s = *stroke;
    if (s.rectangle) {
        if (!released)
            return;
        const auto area = selection(x, y);
        if (!area.empty())
            for (int row = area.top; row <= area.bottom; ++row)
                for (int col = area.left; col <= area.right; ++col)
                    apply_brush(col, row);
    } else if (board().is_oob(x, y)) {
        // Resume on re-entry without connecting the two ends across the board.
        s.lastCell = -1;
    } else {
        const int width = int(level().width), cell = y * width + x;
        if (s.lastCell == -1)
            apply_brush(x, y);
        else if (s.lastCell != cell) {
            // Fill gaps between samples without stacking twice in a stationary cell.
            const int x0 = s.lastCell % width, y0 = s.lastCell / width;
            const int steps = s.tile == 55 ? 1 : std::max(abs(x - x0), abs(y - y0));
            for (int i = 1; i <= steps; ++i) {
                const double t = double(i) / steps;
                apply_brush(std::lround(x0 + (x - x0) * t), std::lround(y0 + (y - y0) * t));
            }
        }
        s.lastCell = cell;
    }
    if (released)
        stroke.reset();
}

void Editor::paint(usize x, usize y, int tile, bool startStroke) {
    if (board().is_oob(x, y))
        return;
    auto& info = level();
    auto cell = board().get(x, y);
    bool spawn = x == info.x && y == info.y;
    if (startStroke)
        checkpoint();
    if (tile == -1) {
        if (spawn)
            info.x = info.y = USIZEMAX;
        cell = WorldElement();
    } else if (tile == 55) {
        info.x = x;
        info.y = y;
        if (!cell.player_can_enter())
            cell = WorldElement();
    } else {
        auto next = brush_cell(tile);
        if ((next.is_robot() || next.is_movable()) &&
            (cell.is_walkable() || cell.is_walkable_movable_stack() || cell.is_robot(1))) {
            if (!cell.is_walkable())
                cell.pop_end();
            cell.push_end(next);
        } else
            cell = next;
        if (spawn && !cell.player_can_enter())
            info.x = info.y = USIZEMAX;
    }
    board().set(x, y, cell);
}

// Shift edits never replace the base, the spawn, or an existing crate.
bool Editor::stack(usize x, usize y, int tile, bool startStroke) {
    if (board().is_oob(x, y))
        return false;
    auto cell = board().get(x, y);
    const usize depth = cell.stack_size();
    if (tile == -1) {
        if (depth <= 1)
            return false;
        cell.pop_end();
    } else {
        if (depth >= WorldElement::MAX_TILES) {
            status = "Stack full (7 tiles).";
            return false;
        }
        if (tile == 55 || (level().x == x && level().y == y)) {
            status = "Player starts cannot be stacked.";
            return false;
        }
        if (tile == WorldElement::SKIP && cell.empty()) {
            status = "Place a base before adding a spacer.";
            return false;
        }
        WorldElement next = brush_cell(tile);
        if (!cell.empty()) {
            if (cell.has_robot() || (next.is_robot() && !cell.is_walkable())) {
                status = "Robots need empty ground, a shadow or an open gate.";
                return false;
            }
            const int base = cell.stacked_tiles[0];
            const bool onShadow = depth == 1 && cell.has_shadow() && next.is_pickup();
            if (cell.is_pickup() || (next.is_pickup() && !onShadow)) {
                status = "Place one pickup on empty ground or a single shadow.";
                return false;
            }
            const bool special = cell.tileset[0] == 0 && base >= 40 && base < 55;
            if (special && !onShadow && !(cell.is_walkable() && (next.is_movable() || next.is_robot()))) {
                status = "Only one crate fits on a shadow or open gate.";
                return false;
            }
            if (next.is_walkable()) {
                status = "Shadows and open gates belong on the floor.";
                return false;
            }
        }
        cell.push_end(next);
    }
    if (startStroke)
        checkpoint();
    board().set(x, y, cell);
    return true;
}

void Editor::open(const LevelSet& source) {
    std::vector<std::unique_ptr<World>> loaded;
    for (const auto& l : source.levels) {
        if (!l.supported())
            throw std::runtime_error("The editor supports box and gem levels.");
        std::unique_ptr<World> world(new World(0, 0, iso, merged));
        WorldSerializer::load(l.path, *world);
        if (world->width() != l.width || world->height() != l.height)
            throw std::runtime_error("Board dimensions disagree with levelset.ini");
        world->validate_sprites();
        for (usize i = 0; i < world->size(); ++i)
            world->data()[i].randomize_item_frames();
        loaded.push_back(std::move(world));
    }
    if (loaded.empty())
        throw std::runtime_error("Empty levelset");
    std::string folder = GetDirectoryPath(source.levels.front().path.c_str());
    directory = FileExists((folder + "/.sokobox-editor").c_str()) ? folder : "";
#ifdef __EMSCRIPTEN__
    if (folder.find(LevelLibrary::root()) != 0)
        directory.clear(); // Editing a bundled levelset always creates a personal copy.
#endif
    writeB =
        !directory.empty() && std::string(GetFileName(source.levels.front().path.c_str())) == "board_0_a.bin";
    boards.swap(loaded);
    set = source;
    select(0);
    dirty = false;
    if (directory.empty()) {
        set.name += " (copy)";
        status = "Opened a copy. Save creates a new set.";
    }
}

namespace {
std::string checked(const std::string& value) {
    auto start = value.find_first_not_of(" \t");
    if (start == std::string::npos || value.find_first_of("\r\n") != std::string::npos)
        throw std::runtime_error("Enter a name for the set and each puzzle.");
    return value.substr(start, value.find_last_not_of(" \t") - start + 1);
}
} // namespace

void Editor::save(const std::string& root) {
    inipp::Ini<char> ini;
    auto& header = ini.sections["Set.Overview"];
    header["LEVELSET_FORMAT"] = header["LEVELSET_FORMAT_REV"] = "0";
    header["LEVELSET_RULESET"] = "sokoban";
    header["LEVELSET_NAME"] = checked(set.name);
    header["LEVELSET_AUTHOR"] = set.author;
    header["LEVELSET_DESCRIPTION"] = set.description;
    header["LEVELSET_COUNT"] = std::to_string(boards.size());
    if (set.music >= 0)
        header["LEVELSET_TRACK"] = LevelSet::track_reference(set.music);
    for (const auto& [id, track] : set.tracks)
        ini.sections["Set.Tracks." + std::to_string(id)] = LevelSet::track_fields(track);
    std::vector<std::string> files;
    bool drafts = false;

    for (const auto& l : set.levels) {
        auto& world = *boards[l.id];
        if (world.is_oob(l.x, l.y))
            throw std::runtime_error("Place a player in level " + std::to_string(l.id + 1) + ".");
        bool target = false;
        for (usize i = 0; i < world.size(); ++i) {
            const auto& c = world.data()[i];
            if (l.gem_goal() ? c.gem_kind(c.pickup_layer()) >= 0 : c.has_shadow()) {
                target = true;
                break;
            }
        }
        bool enabled = l.valid && target;
        if (!enabled)
            drafts = true;
        std::string id = std::to_string(l.id);
        auto& section = ini.sections["Set.Levels." + id];
        section["LEVEL_ID"] = id;
        if (l.track >= 0)
            section["LEVEL_TRACK"] = LevelSet::track_reference(l.track);
        section["LEVEL_NAME"] = checked(l.name);
        section["LEVEL_DESCRIPTION"] = l.description;
        section["LEVEL_HINT"] = l.hint;
        section["LEVEL_VALID"] = enabled ? "true" : "false";
        section["LEVEL_COMPLETE_TYPE"] = l.type;
        section["LEVEL_COMPLETE_TIMEOUT_S"] = std::to_string(l.timeout);
        section["LEVEL_WIDTH"] = std::to_string(l.width);
        section["LEVEL_HEIGHT"] = std::to_string(l.height);
        section["LEVEL_PLAYER_X"] = std::to_string(l.x);
        section["LEVEL_PLAYER_Y"] = std::to_string(l.y);
        // Keep the current generation readable until the descriptor is committed.
        std::string base = "board_" + id;
        files.push_back(base + (writeB ? "_b.bin" : "_a.bin"));
        section["LEVEL_DATA"] = files.back();
    }
    if (directory.empty()) {
        if (!DirectoryExists(root.c_str()) && MakeDirectory(root.c_str()))
            throw std::runtime_error("Cannot create levels directory.");
        for (int n = 1;; ++n) {
            std::string dir = root + "/custom_" + std::to_string(n);
            std::error_code error;
            if (std::filesystem::create_directory(dir, error)) {
                std::ofstream marker(dir + "/.sokobox-editor");
                if (!marker)
                    throw std::runtime_error("Cannot write editor files.");
                directory = dir;
                break;
            }
            if (error && error != std::errc::file_exists)
                throw std::runtime_error("Cannot create levelset folder.");
        }
    }
    for (usize i = 0; i < boards.size(); ++i) {
        std::string path = directory + "/" + files[i];
        WorldSerializer::save(path, *boards[i]);
        World verify(0, 0, iso, merged);
        WorldSerializer::load(path, verify);
        if (verify.width() != boards[i]->width() || verify.height() != boards[i]->height() ||
            !std::equal(verify.data(), verify.data() + verify.size(), boards[i]->data()))
            throw std::runtime_error("Could not verify the saved board.");
    }
    std::string path = directory + "/levelset.ini";
    std::ofstream file(path + ".tmp");
    ini.generate(file);
    file.close();
    std::error_code error;
    if (file)
        std::filesystem::rename(path + ".tmp", path, error);
    if (!file || error)
        throw std::runtime_error("Cannot write levelset.ini");
    for (usize i = 0; i < boards.size(); ++i)
        set.levels[i].path = directory + "/" + files[i];
    persist_browser_files();
    writeB = !writeB;
    dirty = false;
    status = "Saved " + directory + (drafts ? " (includes disabled levels)" : "");
}
