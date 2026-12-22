#include "theme.hpp"
#include "zoom.hpp"
#include "uisprite.hpp"
#include "editor.hpp"
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

namespace {
namespace ui = ImGui;
using theme::skin;
constexpr float side = 244, top = 60, tools = 55, foot = 58;

void box(float x, float y, float w, float h, ImU32 color) {
    ui::GetWindowDrawList()->AddRectFilled({x, y}, {x + w, y + h}, color);
}
void label(float x, float y, const std::string& value, ImU32 color) {
    ui::GetWindowDrawList()->AddText({x, y}, color, value.c_str());
}
bool button(const char* name, float x, float y, float width, bool active = false) {
    ui::SetCursorScreenPos({x, y});
    if (active) {
        ui::PushStyleColor(ImGuiCol_Button, skin.gold);
        ui::PushStyleColor(ImGuiCol_ButtonHovered, skin.selected);
        ui::PushStyleColor(ImGuiCol_Text, skin.navy);
    }
    bool clicked = ui::Button(name, {width, 34});
    if (ui::IsItemHovered())
        ui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (active)
        ui::PopStyleColor(3);
    return clicked;
}
ImU32 sprite_tint(Color color) {
    return IM_COL32(color.r, color.g, color.b, color.a);
}

std::string block_name(int tile) {
    if (tile == robot_brush)
        return "Robot";
    if (tile == WorldElement::SKIP)
        return "Spacer";
    if (tile == 55)
        return "Player start";
    if (auto pickup = pickup_brush(tile))
        return pickup->name;
    if (tile < 35)
        return "Wall " + std::to_string(tile + 1);
    const char* names[] = {"Red", "Green", "Blue", "Yellow", "Plain"};
    const char* types[] = {"crate", "shadow", "gate", "open gate"};
    return std::string(names[tile % 5]) + " " + types[(tile - 35) / 5];
}

// The diamond view uses the same half-width / quarter-height steps as the game.
// Project and pick the ground diamond. Its center is three quarters of
// the way down the square sprite, including for flat tiles like open gates.
struct Grid {
    bool iso;
    float size, cx, cy;
    float footprintOffset() const { return iso ? size * 0.25f : 0.f; }
    f32_2 project(float x, float y) const {
        if (iso)
            return {cx + (x - y) * size / 2, cy + (x + y) * size / 4};
        return {cx + x * size, cy + y * size};
    }
    f32_2 inverse(float x, float y) const {
        float a = (x - cx) / size, b = (y - cy) / size;
        if (iso)
            return {a + 2 * b, 2 * b - a};
        return {a, b};
    }
    void cell(f32_2 p, ImU32 fill, ImU32 border, float line = 1) const {
        auto* draw = ui::GetWindowDrawList();
        float x = p.x, y = p.y, r = size / 2;
        if (iso) {
            ImVec2 a{x, y - r / 2}, b{x + r, y}, c{x, y + r / 2}, d{x - r, y};
            draw->AddQuadFilled(a, b, c, d, fill);
            draw->AddQuad(a, b, c, d, border, line);
        } else {
            draw->AddRectFilled({x - r, y - r}, {x + r, y + r}, fill);
            draw->AddRect({x - r, y - r}, {x + r, y + r}, border, 0, line);
        }
    }
};
} // namespace

void Editor::palette() {
    float h = ui::GetIO().DisplaySize.y;
    box(0, top, side, h - top - foot, skin.panel);
    label(16, top + 15, "Block select", skin.gold);
    ui::SetCursorScreenPos({10, top + 47});
    ui::BeginChild("palette", {side - 10, h - top - foot - 50});
    auto* draw = ui::GetWindowDrawList();
    auto item = [&](int id) {
        ui::PushID(id);
        auto pos = ui::GetCursorScreenPos();
        const bool actor = id == 55 || id == robot_brush;
        float w = actor ? 206 : 38;
        if (ui::InvisibleButton("block", {w, 38}, ImGuiButtonFlags_EnableNav))
            brush = id;
        bool hover = ui::IsItemHovered();
        if (hover) {
            ui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ui::SetTooltip("%s", id == WorldElement::SKIP ? "Shift + left click to leave one tier empty"
                                                         : block_name(id).c_str());
        }
        box(pos.x, pos.y, w, 38, brush == id ? skin.gold : hover ? skin.muted : skin.brush);
        if (brush == id)
            box(pos.x + 2, pos.y + 2, w - 4, 34, skin.navy);
        if (id == WorldElement::SKIP) {
            label(pos.x + 4, pos.y + 10, "Gap", skin.mint);
        } else {
            draw->AddCallback(ui::GetPlatformIO().DrawCallback_SetSamplerNearest, nullptr);
            if (auto pickup = pickup_brush(id)) {
                ui_sprite(iso.atlas_ref(Pickup::atlas), pickup->sprite() + item_frame(), pos.x + 19, pos.y + 19, 36);
            } else if (actor) {
                ui_sprite(iso.atlas_ref(IsometricView::PLAYER_ATLAS), item_frame() % 4, pos.x + 19, pos.y + 19,
                          36, id == robot_brush ? sprite_tint(WorldElement::ROBOT_TINT) : IM_COL32_WHITE);
            } else
                ui_sprite(iso.atlas_ref(0), id, pos.x + 19, pos.y + 19, 36);
            draw->AddCallback(ui::GetPlatformIO().DrawCallback_SetSamplerLinear, nullptr);
        }
        if (actor)
            label(pos.x + 48, pos.y + 10, block_name(id), hover && brush != id ? skin.navy : skin.cream);
        ui::PopID();
    };
    item(55);
    ui::TextColored(ImColor(skin.muted), "Gems");
    for (int i = 0; i < int(gem_types.size()); ++i) {
        if (i)
            ui::SameLine(0, 4);
        item(first_gem_brush + i);
    }
    ui::TextColored(ImColor(skin.muted), "Items");
    for (int i = 0; i < int(item_types.size()); ++i) {
        if (i % 5)
            ui::SameLine(0, 4);
        item(first_item_brush + i);
    }
    ui::TextColored(ImColor(skin.muted), "Enemies");
    item(robot_brush);
    const char* titles[] = {"Crates", "Shadows", "Gates", "Lowered gates", "Walls & blocks"};
    for (int group = 0; group < 5; ++group) {
        ui::Dummy({0, 2});
        ui::TextColored(ImColor(skin.muted), "%s", titles[group]);
        // Sprite 34 is fully transparent and would create an invisible wall.
        for (int i = 0; i < (group == 4 ? 34 : 5); ++i) {
            if (i % 5)
                ui::SameLine(0, 4);
            item(group == 4 ? i : 35 + group * 5 + i);
        }
    }
    ui::SameLine(0, 4);
    item(WorldElement::SKIP);
    ui::EndChild();
}

void Editor::preview() {
    float w = ui::GetIO().DisplaySize.x, h = ui::GetIO().DisplaySize.y;
    const auto& l = level();
    float left = side, right = w, upper = top + tools, lower = h - foot;
    float areaW = right - left, areaH = lower - upper;
    box(left, upper, areaW, areaH, skin.canvas);
    ui::SetCursorScreenPos({left, upper});
    ui::InvisibleButton("canvas", {areaW, areaH},
                        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                            ImGuiButtonFlags_MouseButtonMiddle);
    bool hover = ui::IsItemHovered();
    auto& io = ui::GetIO();
    const float cols = diamond ? (l.width + l.height) * 0.5f : l.width;
    const float rows = diamond ? (l.width + l.height + 2) * 0.25f : l.height;
    const float base = std::max(1.f, std::min((areaW - 38) / cols, (areaH - 38) / rows));
    // Cap the stored zoom at the same 148 px limit as the rendered tiles.
    const float maxZoom = std::min(32.f, 148.f / base);
    zoom = std::min(zoom, maxZoom);
    auto tileSize = [&] { return std::max(1.f, floorf(base * zoom)); };
    const float oldSize = tileSize();
    if (hover && io.MouseWheel)
        zoom = wheel_zoom(zoom, io.MouseWheel, 1.18f, diamond ? 0.4f : 1.f, maxZoom);
    const float size = tileSize();
    if (size != oldSize) {
        const float factor = size / oldSize;
        pan.x = pan.x * factor + (io.MousePos.x - (left + right) / 2) * (1 - factor);
        pan.y = pan.y * factor + (io.MousePos.y - (upper + lower) / 2) * (1 - factor);
    }
    if (ui::IsItemActive() && ui::IsMouseDragging(ImGuiMouseButton_Middle)) {
        pan.x += io.MouseDelta.x;
        pan.y += io.MouseDelta.y;
    }
    float limitX = std::max(0.f, (size * cols - areaW + 38) / 2);
    float limitY = std::max(0.f, (size * rows - areaH + 38) / 2);
    pan.x = std::max(-limitX, std::min(limitX, pan.x));
    pan.y = std::max(-limitY, std::min(limitY, pan.y));
    Grid grid{diamond, size, 0, 0};
    auto center = grid.project((l.width - 1) * 0.5f, (l.height - 1) * 0.5f);
    grid.cx = (left + right) / 2 + pan.x - center.x;
    // Center the full sprite bounds, leaving room above the rear diamond.
    grid.cy = (upper + lower) / 2 + pan.y - center.y + grid.footprintOffset();
    auto mouse = grid.inverse(io.MousePos.x, io.MousePos.y);
    int mx = int(floorf(mouse.x + 0.5f)), my = int(floorf(mouse.y + 0.5f));
    bool valid = hover && !board().is_oob(mx, my);
    if (hover && (ui::IsMouseClicked(0) || ui::IsMouseClicked(1))) {
        stroke = ui::IsMouseClicked(1) ? 1 : 0;
        stackStroke = io.KeyShift;
        strokeChanged = false;
        lastCell = -1;
    }
    if (stroke != -1 && !ui::IsMouseDown(stroke))
        stroke = -1;
    if (!valid && stroke != -1)
        stroke = -1;
    if (valid && stroke != -1) {
        int width = int(l.width), cell = my * width + mx;
        int tile = stroke ? -1 : brush;
        auto apply = [&](int x, int y) {
            if (stackStroke) {
                if (stack(x, y, tile, !strokeChanged))
                    strokeChanged = true;
            } else if (tile == WorldElement::SKIP) {
                status = "Shift + left click to add a spacer.";
            } else {
                paint(x, y, tile, !strokeChanged);
                strokeChanged = true;
            }
        };
        if (lastCell == -1)
            apply(mx, my);
        else if (lastCell != cell) {
            // Fill gaps between mouse samples without erasing a second tier
            // just because the pointer stayed in the same cell.
            int x0 = lastCell % width, y0 = lastCell / width;
            int steps = tile == 55 ? 1 : std::max(abs(mx - x0), abs(my - y0));
            for (int i = 1; i <= steps; ++i) {
                double t = double(i) / steps;
                apply(std::lround(x0 + (mx - x0) * t), std::lround(y0 + (my - y0) * t));
            }
        }
        lastCell = cell;
    }
    auto* draw = ui::GetWindowDrawList();
    draw->PushClipRect({left, upper}, {right, lower}, true);
    draw->AddCallback(ui::GetPlatformIO().DrawCallback_SetSamplerNearest, nullptr);
    // Traverse in painter order. Skip cells outside the clipped canvas.
    int width = int(l.width), height = int(l.height);
    for (int pass = 0; pass < 2; ++pass) {
        for (int sum = 0; sum < width + height - 1; ++sum)
            for (int x = std::max(0, sum - height + 1); x <= std::min(width - 1, sum); ++x) {
                int y = sum - x;
                auto p = grid.project(x, y);
                if (p.x + size < left || p.x - size > right || p.y + size < upper || p.y - size * 4 > lower)
                    continue;
                if (!pass) {
                    grid.cell(p, sum % 2 ? skin.darkCell : skin.lightCell,
                              skin.line);
                    continue;
                }
                p.y -= grid.footprintOffset();
                const auto& cell = board().get_ref(x, y);
                float rise = 0;
                for (usize i = 0; i < cell.stacked_tiles.size(); ++i) {
                    int tile = cell.stacked_tiles[i];
                    if (tile == WorldElement::END)
                        break;
                    if (tile != WorldElement::SKIP && cell.atlas(i) < iso.atlas_count()) {
                        float scale = diamond ? 1.f : 0.88f;
                        if (!diamond && i && cell.has_floor_overlay())
                            scale = 0.58f;
                        if (cell.pickup_at(i) || cell.is_robot(i))
                            tile += (cell.anim_step[i] + item_frame()) % cell.animation_steps[i];
                        const float lift = diamond ? IsometricView::sprite_lift(cell.atlas(i), size) : 0.f;
                        ui_sprite(iso.atlas_ref(cell.atlas(i)), tile, p.x, p.y - rise - lift, roundf(size * scale),
                                  sprite_tint(cell.tint(i)));
                    }
                    if (diamond && !cell.has_floor_overlay())
                        rise += size * 0.5f;
                }
                if (!diamond && size >= 32 && cell.stack_size() > 1) {
                    const float bx = p.x + size / 2 - 19, by = p.y - size / 2 + 2;
                    box(bx, by, 17, 18, skin.navy);
                    label(bx + 3, by, std::to_string(cell.stack_size()), skin.gold);
                }
                if (x == int(l.x) && y == int(l.y))
                    ui_sprite(iso.atlas_ref(IsometricView::PLAYER_ATLAS), 0, p.x,
                           p.y - (diamond ? IsometricView::sprite_lift(IsometricView::PLAYER_ATLAS, size) : 0.f),
                           diamond ? size : roundf(size * 0.88f));
            }
    }
    draw->AddCallback(ui::GetPlatformIO().DrawCallback_SetSamplerLinear, nullptr);
    if (valid)
        grid.cell(grid.project(mx, my), skin.cursor, skin.gold, 3);
    draw->PopClipRect();
    if (valid) {
        const auto depth = board().get_ref(mx, my).stack_size();
        const float y = io.MousePos.y > lower - 40 ? upper + 5 : lower - 33;
        box(left + 6, y, 210, 28, skin.navy);
        label(left + 14, y + 5, std::to_string(mx) + ", " + std::to_string(my) +
              "   Stack " + std::to_string(depth) + "/" + std::to_string(WorldElement::MAX_TILES), skin.mint);
    }
}

void Editor::settings() {
    float w = ui::GetIO().DisplaySize.x, h = ui::GetIO().DisplaySize.y;
    float size = std::min(w - 64, 820.f), left = (w - size) / 2, y = std::max(28.f, (h - 550) / 2);
    auto& l = draft.levels[current];
    label(left, y, "Levelset settings", skin.gold);
    box(left - 16, y + 42, size + 32, 396, skin.panel);
    auto field = [](const char* title, std::string& value) {
        ui::TextUnformatted(title);
        ui::SetNextItemWidth(-1);
        ui::InputText((std::string("##") + title).c_str(), &value);
        ui::Dummy({0, 5});
    };
    float col = size / 2 - 20;
    ui::SetCursorScreenPos({left, y + 58});
    ui::BeginChild("set fields", {col, 370});
    field("Levelset name", draft.name);
    field("Author", draft.author);
    field("Set description", draft.description);
    ui::TextColored(ImColor(skin.mint), "Level goal");
    if (ui::RadioButton("Boxes", !l.gem_goal()))
        l.type = "box";
    ui::SameLine();
    if (ui::RadioButton("Gems", l.gem_goal()))
        l.type = "gem";
    ui::Text("Level %zu of %zu", current + 1, boards.size());
    ui::TextWrapped("Use the start block for the player. Resizing keeps the top left.");
    if (boards.size() > 1 && ui::Button("Remove level", {col, 32}))
        page = Page::Delete;
    ui::EndChild();
    ui::SetCursorScreenPos({left + col + 40, y + 58});
    ui::BeginChild("level fields", {col, 370});
    field("Level name", l.name);
    field("Level description", l.description);
    field("Hint", l.hint);
    ui::TextUnformatted("Width");
    ui::SameLine(col / 2 + 2);
    ui::TextUnformatted("Height");
    ui::SetNextItemWidth(col / 2 - 6);
    ui::InputInt("##width", &newWidth, 1, 5);
    ui::SameLine();
    ui::SetNextItemWidth(-1);
    ui::InputInt("##height", &newHeight, 1, 5);
    ui::TextUnformatted("Seconds (0 = unlimited)");
    ui::SetNextItemWidth(-1);
    ui::InputInt("##timeout", &timeout, 5, 60);
    ui::Checkbox("Enabled in New Game", &l.valid);
#ifndef __EMSCRIPTEN__
    ui::TextUnformatted("Music track");
    ui::SetNextItemWidth(-1);
    const auto* selected = draft.track(l.track);
    if (ui::BeginCombo("##track", selected ? selected->name.c_str() : "None")) {
        if (ui::Selectable("None", l.track < 0))
            l.track = -1;
        auto list = [&](const LevelSet::Tracks& tracks) {
            for (const auto& [id, track] : tracks) {
                ui::PushID(id);
                if (ui::Selectable(track.name.c_str(), l.track == id))
                    l.track = id;
                ui::PopID();
            }
        };
        ui::PushStyleColor(ImGuiCol_Text, defaultTrackColor);
        list(LevelSet::default_tracks());
        ui::PopStyleColor();
        list(draft.tracks);
        ui::EndCombo();
    }
#endif
    ui::EndChild();
    label(left, y + 449, status, skin.gold);
    if (button("Cancel", left, y + 486, 120) || IsKeyPressed(KEY_ESCAPE)) {
        page = Page::Board;
        status.clear();
    }
    if (button("Apply", left + size - 140, y + 486, 140, true)) {
        if (newWidth <= 0 || newHeight <= 0 || newWidth > 1048576 / newHeight || timeout < 0 ||
            timeout > 999999999)
            status = "Check the board dimensions and time limit.";
        else {
            l.timeout = timeout;
            set = draft;
            resize(newWidth, newHeight);
            page = Page::Board;
            dirty = true;
            status.clear();
        }
    }
}

void Editor::picker() {
    float w = ui::GetIO().DisplaySize.x, h = ui::GetIO().DisplaySize.y;
    float size = std::min(w - 64, 680.f), left = (w - size) / 2;
    label(left, 34, "Open a levelset", skin.gold);
    label(left, 68,
          dirty ? "Unsaved edits will be replaced. Save changes first." : "Imported sets open as copies.",
          dirty ? skin.gold : skin.muted);
    ui::SetCursorScreenPos({left, 112});
    ui::BeginChild("open sets", {size, h - 245});
    for (auto& error : library.errors)
        ui::TextWrapped("%s", error.c_str());
    for (usize i = 0; i < library.sets.size(); ++i) {
        const auto& source = library.sets[i];
        ui::PushID(int(i));
        std::string name = source.display_name() + "    /    " + std::to_string(source.levels.size()) +
                           (source.levels.size() == 1 ? " level" : " levels");
        if (ui::Button(name.c_str(), {-1, 46})) {
            try {
                open(source);
            } catch (const std::exception& e) {
                status = e.what();
            }
        }
        ui::PopID();
    }
    ui::EndChild();
    label(left, h - 118, status, skin.gold);
    if (button("Cancel", left, h - 66, 120) || IsKeyPressed(KEY_ESCAPE)) {
        page = Page::Board;
        status.clear();
    }
}

Editor::Action Editor::draw() {
    float w = ui::GetIO().DisplaySize.x, h = ui::GetIO().DisplaySize.y;
    box(0, 0, w, h, skin.navy);
#ifndef __EMSCRIPTEN__
    if (page == Page::Sequencer) {
        sequencer();
        return Action::None;
    }
#endif
    if (page == Page::Settings) {
        settings();
        return Action::None;
    }
    if (page == Page::Open) {
        picker();
        return Action::None;
    }
    if (page == Page::Delete) {
        label(w / 2 - 205, h / 2 - 70, "Remove level " + std::to_string(current + 1) + " from this set?",
              skin.gold);
        label(w / 2 - 205, h / 2 - 34, "Save to update the files on disk.", skin.muted);
        if (button("Cancel", w / 2 - 205, h / 2 + 24, 130) || IsKeyPressed(KEY_ESCAPE))
            page = Page::Settings;
        if (button("Remove", w / 2 + 44, h / 2 + 24, 158, true))
            remove_level();
        return Action::None;
    }
    if (page == Page::Confirm) {
        label(w / 2 - 205, h / 2 - 70, "Replace this workspace with a new set?", skin.gold);
        label(w / 2 - 205, h / 2 - 34, "Unsaved changes will be lost.", skin.muted);
        if (button("Cancel", w / 2 - 205, h / 2 + 24, 130) || IsKeyPressed(KEY_ESCAPE))
            page = Page::Board;
        if (button("New set", w / 2 + 44, h / 2 + 24, 158, true))
            new_set();
        return Action::None;
    }
    auto& io = ui::GetIO();
    float left = w - 596;
#ifndef __EMSCRIPTEN__
    left -= 144;
    if (music && button("Sequencer", w - 542, 13, 134)) {
        draft = set;
        selectedTrack = draft.track(level().track) ? level().track : first_track();
        refreshTrack = true;
        trackError.clear();
        seek = 0;
        page = Page::Sequencer;
        status.clear();
    }
#endif
    if (left > 160)
        label(16, 21, "Level editor", skin.gold);
    if (button("New set", left, 13, 98)) {
        if (dirty)
            page = Page::Confirm;
        else
            new_set();
    }
    if (button("Open", left + 108, 13, 80)) {
        library.scan(LevelLibrary::root());
        page = Page::Open;
        status.clear();
    }
    if (button("Settings", w - 398, 13, 112)) {
        draft = set;
        newWidth = level().width;
        newHeight = level().height;
        timeout = level().timeout;
        page = Page::Settings;
        status.clear();
    }
    if (button("Save", w - 276, 13, 80, true) || (io.KeyCtrl && ui::IsKeyPressed(ImGuiKey_S, false))) {
        try {
            save(LevelLibrary::root());
        } catch (const std::exception& e) {
            status = e.what();
        }
    }
    if (button("Test", w - 186, 13, 80)) {
        if (board().is_oob(level().x, level().y))
            status = "Place a player start before testing.";
        else
            return Action::Test;
    }
    if (button("Menu", w - 96, 13, 80) || IsKeyPressed(KEY_ESCAPE)) {
        if (dirty)
            status = "Unsaved workspace retained until exit.";
        return Action::Home;
    }
    palette();
    float x = side + 12;
    if (button("Iso", x, top + 10, 55, diamond) && !diamond) {
        diamond = true;
        reset_view();
    }
    if (button("2D", x + 60, top + 10, 48, !diamond) && diamond) {
        diamond = false;
        reset_view();
    }
    if (button("Fit", x + 114, top + 10, 52))
        reset_view();
    ui::BeginDisabled(history.empty());
    bool back = button("Undo", x + 176, top + 10, 64);
    ui::EndDisabled();
    ui::BeginDisabled(future.empty());
    bool forward = button("Redo", x + 245, top + 10, 64);
    ui::EndDisabled();
    if (back || (io.KeyCtrl && ui::IsKeyPressed(ImGuiKey_Z)))
        undo();
    if (forward || (io.KeyCtrl && ui::IsKeyPressed(ImGuiKey_Y)))
        undo(true);
    ui::SetCursorScreenPos({x + 320, top + 10});
    ui::SetNextItemWidth(w - x - 393);
    ui::PushStyleVar(ImGuiStyleVar_FramePadding, {6, 8});
    std::string name = std::to_string(current + 1) + ". " + level().name;
    if (ui::BeginCombo("##puzzles", name.c_str())) {
        for (usize i = 0; i < boards.size(); ++i) {
            std::string item = std::to_string(i + 1) + ". " + set.levels[i].name;
            if (ui::Selectable(item.c_str(), i == current))
                select(i);
        }
        ui::EndCombo();
    }
    ui::PopStyleVar();
    if (button("+", w - 63, top + 10, 48))
        add_level(level().width, level().height);
    if (ui::IsItemHovered())
        ui::SetTooltip("Add level to this set");
    preview();
    label(12, h - 48, block_name(brush), skin.gold);
    auto& l = level();
    label(12, h - 24,
          std::to_string(l.width) + " x " + std::to_string(l.height) + (dirty ? "  * Unsaved" : ""), skin.muted);
    if (io.KeyShift)
        label(side + 12, h - 48, "Shift + Left stack    Shift + Right unstack", skin.gold);
    else
        label(side + 12, h - 48, "Left place  Right clear cell  Shift stack  Wheel zoom", skin.muted);
    std::string line =
        status.empty() ? (board().is_oob(l.x, l.y) ? "Place a player start." : set.name + "  /  " + l.name)
                       : status;
    label(side + 12, h - 25, line, status.empty() ? skin.mint : skin.gold);
    return Action::None;
}
