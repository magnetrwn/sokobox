#include "theme.hpp"
#include "gameui.hpp"
#include "trackpicker.hpp"
#include "build_label.hpp"
#include <imgui.h>
#include <backends/imgui_impl_opengl3.h>
#include <cstdio>
#include <random>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace {
namespace ui = ImGui;
using theme::skin;
float width() {
    return ui::GetIO().DisplaySize.x;
}
float height() {
    return ui::GetIO().DisplaySize.y;
}

void rect(float x, float y, float w, float h, ImU32 color) {
    ui::GetWindowDrawList()->AddRectFilled({x, y}, {x + w, y + h}, color);
}

void text(float x, float y, const std::string& value, ImU32 color, float size = 18) {
    ui::PushFont(nullptr, size);
    ui::GetWindowDrawList()->AddText({roundf(x), roundf(y)}, color, value.c_str());
    ui::PopFont();
}

float text_width(const char* value, float size) {
    ui::PushFont(nullptr, size);
    const float width = ui::CalcTextSize(value).x;
    ui::PopFont();
    return width;
}

void centered(float x, float y, const std::string& value, ImU32 color, float size = 18) {
    ui::PushFont(nullptr, size);
    ui::GetWindowDrawList()->AddText({roundf(x - ui::CalcTextSize(value.c_str()).x / 2), roundf(y)}, color,
                                     value.c_str());
    ui::PopFont();
}

constexpr float countSide = 26;

// x is the boundary between the matched count and the highlighted total.
void draw_count(float x, float centerY, usize matched, usize total, ImU32 label, ImU32 accent, float size,
                float side = countSide) {
    const float top = centerY - size / 2;
    centered(x - side / 2, top, std::to_string(matched), label, size);
    rect(x, centerY - side / 2, side, side, accent);
    centered(x + side / 2, top, std::to_string(total), skin.panel, size);
}

bool button(const char* label, float x, float y, float w, float h, bool primary = false, bool enabled = true) {
    const float font = h >= 50 ? 24 : 17;
    if (!enabled) {
        rect(x, y, w, h, skin.navy);
        centered(x + w / 2, y + (h - font) / 2, label, skin.muted, font);
        return false;
    }
    ui::SetCursorScreenPos({x, y});
    bool pressed = ui::InvisibleButton(label, {w, h}, ImGuiButtonFlags_EnableNav);
    bool hover = ui::IsItemHovered() || ui::IsItemFocused();
    if (ui::IsItemHovered())
        ui::SetMouseCursor(ImGuiMouseCursor_Hand);
    bool down = ui::IsItemActive();
    rect(x - 3, y - 3, w + 6, h + 9, skin.ink);
    rect(x, y + 4, w, h, primary ? skin.primaryShadow : skin.shadow);
    if (down)
        y += 4;
    rect(x, y, w, h,
         primary ? (hover ? skin.cream : skin.gold)
                 : (hover ? skin.hover : skin.button));
    rect(x, y, w, 3, primary ? skin.cream : (hover ? skin.hoverHighlight : skin.bevel));
    centered(x + w / 2, y + (h - font) / 2, label, primary ? skin.ink : skin.cream, font);
    return pressed;
}

std::string clock_text(unsigned long long seconds) {
    char value[32];
    snprintf(value, sizeof(value), "%02llu:%02llu", seconds / 60, seconds % 60);
    return value;
}

bool library_row(const std::string& title, const std::string& detail, const std::string& value) {
    const auto pos = ui::GetCursorScreenPos();
    const float right = pos.x + ui::GetContentRegionAvail().x;
    const bool clicked = ui::Button("##row", {-1, 38});
    if (ui::IsItemVisible()) {
        auto* draw = ui::GetWindowDrawList();
        const float valueX = right - 12 - text_width(value.c_str(), 16);
        const float detailX = std::min(right - 198, valueX - 16 - text_width(detail.c_str(), 16));
        draw->PushClipRect(pos, {detailX - 10, pos.y + 38}, true);
        text(pos.x + 12, pos.y + 10, title, ui::GetColorU32(skin.cream));
        draw->PopClipRect();
        text(detailX, pos.y + 11, detail, ui::GetColorU32(skin.muted), 16);
        text(valueX, pos.y + 11, value, ui::GetColorU32(skin.gold), 16);
    }
    return clicked;
}

void hue_slider(const char* label, float left, float track, float w, int& hue) {
    ui::PushID(label);
    rect(left - 3, track - 3, w + 6, 30, skin.ink);
    for (int i = 0; i < 6; ++i) {
        ImU32 a = ImColor::HSV(i / 6.f, 0.6f, 0.74f);
        ImU32 b = ImColor::HSV((i + 1) / 6.f, 0.6f, 0.74f);
        ui::GetWindowDrawList()->AddRectFilledMultiColor(
            {left + i * w / 6, track}, {left + (i + 1) * w / 6, track + 24}, a, b, b, a);
    }
    ui::SetCursorScreenPos({left, track});
    ui::SetNextItemWidth(w);
    for (auto slot : {ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive})
        ui::PushStyleColor(slot, IM_COL32_BLACK_TRANS);
    ui::SliderInt("##hue", &hue, 0, 359, "", ImGuiSliderFlags_NoInput);
    ui::PopStyleColor(3);
    text(left, track - 25, std::string(label) + "   " + std::to_string(hue) + "°", skin.cream);
    ui::PopID();
}

void keymap(float x, float y, MovementLayout layout) {
    centered(x, y - 254, "Keymap", skin.gold, 32);
    constexpr float line = 22;
    float top = y - 214, nextRow = top;
    auto group = [&](int rows) {
        const float h = 16 + line * rows;
        rect(x - 198, top, 396, h, skin.panel);
        nextRow = top + 10;
        top += h + 10;
    };
    auto row = [&](const std::string& key, const char* action) {
        text(x - 180, nextRow, key, skin.gold, 17);
        text(x - 36, nextRow, action, skin.cream, 17);
        nextRow += line;
    };

    const auto* keys = movement_keys(layout);
    group(4);
    row(std::string(1, keys[2]), "Move up-left");
    row(std::string(1, keys[0]), "Move up-right");
    row(std::string(1, keys[3]), "Move down-left");
    row(std::string(1, keys[1]), "Move down-right");

    group(6);
    row("Shift", "Run");
    row("Z", "Undo");
    row("H", "Show / hide hint");
    row("R", "Restart");
    row("Esc", "Back");
    row("Space", "Pause / resume replay");

    group(3);
    row("Hold Ctrl", "Select an item");
    row("Ctrl + A / D", "Previous / next item");
    row("Release Ctrl", "Use (select X to cancel)");

    group(3);
    row("Left drag", "Pan camera");
    row("Wheel", "Zoom");
    row("Right click", "Recenter camera");
}

void backdrop() {
    auto* draw = ui::GetWindowDrawList();
    const auto dusk = skin.dusk;
    draw->AddRectFilledMultiColor({0, 0}, {width(), height()}, skin.ink, skin.ink, dusk, dusk);
    // Jitter one star per region so window dimensions cannot introduce gaps.
    static const auto stars = [] {
        std::array<ImVec2, 88> points;
        std::mt19937 seed(397);
        std::uniform_real_distribution<float> jitter(0.08f, 0.92f);
        for (usize i = 0; i < points.size(); ++i)
            points[i] = {(i % 11 + jitter(seed)) / 11, (i / 11 + jitter(seed)) / 8};
        return points;
    }();
    for (usize i = 0; i < stars.size(); ++i) {
        float x = roundf(stars[i].x * width()), y = roundf(stars[i].y * height());
        if (i % 9 == 0) {
            rect(x - 3, y, 9, 3, skin.brightStar);
            rect(x, y - 3, 3, 9, skin.brightStar);
        } else
            rect(x, y, 3, 3, skin.star);
    }
}

// Seven rows per letter. Draw at integer scale to keep the title crisp.
void logo(float cx, float y, int scale) {
    const int letters[][7] = {{30, 17, 16, 31, 1, 17, 15},  {14, 17, 17, 17, 17, 17, 14},
                              {17, 18, 20, 24, 20, 18, 17}, {14, 17, 17, 17, 17, 17, 14},
                              {30, 17, 17, 30, 17, 17, 30}, {14, 17, 17, 17, 17, 17, 14},
                              {17, 17, 10, 4, 10, 17, 17}};
    float x = roundf(cx - 20.5f * scale);
    // A pixel outline keeps the letters distinct as sprites cross behind them.
    const int border = std::max(1, scale / 3);
    for (int layer = 3; layer >= 0; --layer)
        for (int i = 0; i < 7; ++i)
            for (int r = 0; r < 7; ++r)
                for (int c = 0; c < 5; ++c)
                    if (letters[i][r] & (16 >> c)) {
                        if (layer == 3) {
                            rect(x + (6 * i + c) * scale - border, y + r * scale - border,
                                 scale + 2 * border, 2 * scale + 2 * border, skin.ink);
                            continue;
                        }
                        rect(x + (6 * i + c) * scale, y + r * scale + layer * scale / 2, scale, scale,
                             layer == 2   ? skin.ink
                             : layer == 1 ? skin.titleShadow
                             : r < 4      ? skin.cream
                                          : skin.gold);
                    }
}

void frame_input() {
    auto& io = ui::GetIO();
    io.DisplaySize = {float(GetScreenWidth()), float(GetScreenHeight())};
    io.DeltaTime = std::max(GetFrameTime(), 0.0001f);
    io.AddFocusEvent(IsWindowFocused());
    auto mouse = GetMousePosition();
    io.AddMousePosEvent(mouse.x, mouse.y);
    for (int i = 0; i < 3; ++i)
        io.AddMouseButtonEvent(i, IsMouseButtonDown(i));
    io.AddMouseWheelEvent(0, GetMouseWheelMove());
    const struct {
        int key;
        ImGuiKey imgui;
    } keys[] = {{KEY_UP, ImGuiKey_UpArrow},
                {KEY_DOWN, ImGuiKey_DownArrow},
                {KEY_LEFT, ImGuiKey_LeftArrow},
                {KEY_RIGHT, ImGuiKey_RightArrow},
                {KEY_TAB, ImGuiKey_Tab},
                {KEY_ENTER, ImGuiKey_Enter},
                {KEY_SPACE, ImGuiKey_Space},
                {KEY_HOME, ImGuiKey_Home},
                {KEY_END, ImGuiKey_End},
                {KEY_BACKSPACE, ImGuiKey_Backspace},
                {KEY_DELETE, ImGuiKey_Delete},
                {KEY_A, ImGuiKey_A},
                {KEY_C, ImGuiKey_C},
                {KEY_V, ImGuiKey_V},
                {KEY_X, ImGuiKey_X},
                {KEY_S, ImGuiKey_S},
                {KEY_Z, ImGuiKey_Z},
                {KEY_Y, ImGuiKey_Y}};
    for (auto k : keys)
        io.AddKeyEvent(k.imgui, IsKeyDown(k.key));
    io.AddKeyEvent(ImGuiMod_Ctrl, IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL));
    io.AddKeyEvent(ImGuiMod_Shift, IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT));
    for (int c = GetCharPressed(); c; c = GetCharPressed())
        io.AddInputCharacter(c);
    ImGui_ImplOpenGL3_NewFrame();
    ui::NewFrame();
#ifdef __EMSCRIPTEN__
    EM_ASM({ Module.editingText = !!$0; }, io.WantTextInput);
#endif
}

// Grow left from the move counter and reserve the rest of the bar for the title.
float item_bar(const Puzzle& p, const IsometricView& view, float right) {
    auto* draw = ui::GetWindowDrawList();
    const auto& atlas = view.atlas_ref(Pickup::atlas);
    for (int i = int(p.items.size()) - 1; i >= 0; --i) {
        if (!p.items[i])
            continue;
        const bool selected = p.selected_item() == i;
        const auto count = std::to_string(p.items[i]);
        const float left = right - 54 - std::max(16.f, text_width(count.c_str(), 18));
        rect(left, 9, right - left, 44, selected ? skin.gold : skin.panel);
        draw->AddCallback(ui::GetPlatformIO().DrawCallback_SetSamplerNearest, nullptr);
        ui_sprite(atlas, item_types[i].sprite() + item_frame(), left + 22, 31, 48);
        draw->AddCallback(ui::GetPlatformIO().DrawCallback_SetSamplerLinear, nullptr);
        centered((left + 36 + right) / 2, 22, count, selected ? skin.panel : skin.cream);
        right = left - 6;
    }
    if (p.selected_item() != no_selection) {
        const bool selected = p.selected_item() == cancel_item;
        const float left = right - 44;
        rect(left, 9, 44, 44, selected ? skin.gold : skin.panel);
        const auto color = selected ? skin.panel : skin.cream;
        for (int i = 0; i < 5; ++i) {
            rect(left + 12 + i * 4, 21 + i * 4, 4, 4, color);
            rect(left + 28 - i * 4, 21 + i * 4, 4, 4, color);
        }
        right = left - 6;
    }
    return right;
}

struct GoalGroup {
    const char* label;
    int sprite;
    ImU32 color;
    usize current, total;
    const char* status;
};

void goal_counts(const Puzzle& p, const IsometricView& view, float countSize, float right) {
    constexpr ImU32 red = IM_COL32(255, 131, 117, 255), green = IM_COL32(108, 235, 194, 255),
                    blue = IM_COL32(100, 202, 255, 255), yellow = IM_COL32(255, 201, 97, 255),
                    plain = IM_COL32(255, 243, 210, 255);
    const bool gems = p.info.gem_goal();
    constexpr auto inactive = "Gate: inactive";
    std::array<GoalGroup, 5> groups{};
    usize count = 0;
    if (gems) {
        const ImU32 colors[] = {yellow, blue, green, plain};
        const int frame = item_frame();
        for (usize i = 0; i < gem_types.size(); ++i) {
            if (!p.gems[i].total)
                continue;
            const auto& gem = gem_types[i];
            groups[count++] = {gem.name, gem.sprite() + frame, colors[i], p.gems[i].collected,
                               p.gems[i].total, {}};
        }
    } else {
        const char* names[] = {"Red", "Green", "Blue", "Yellow", "Plain"};
        const ImU32 colors[] = {red, green, blue, yellow, plain};
        const int first = El::MOVABLE_CRATE_RED().stacked_tiles[0];
        for (usize i = 0; i < p.colors.size(); ++i) {
            const auto& c = p.colors[i];
            if (!c.targets && !c.gates)
                continue;
            auto& group = groups[count++];
            group = {names[i], first + int(i), colors[i], c.matched, c.targets, {}};
            group.status = !c.gates ? "No gate" : c.active() ? "Gate: active" : inactive;
        }
    }

    if (!count)
        return;

    // Reserve identical icon, label and count columns, even for narrow animation frames.
    constexpr float labelSize = 17, gateSize = 14, iconColumn = 46;
    // Keep the columns fixed when the gate circuit changes state.
    const float gateWidth = gems ? 0.f : text_width(inactive, gateSize);
    float labelWidth = 0;
    for (usize i = 0; i < count; ++i)
        labelWidth = std::max(labelWidth, text_width(groups[i].label, labelSize));
    const float countOffset = labelWidth + 6 + countSide;
    const float groupWidth = iconColumn + std::max(countOffset + countSide, gateWidth);
    const float step = std::min(groupWidth + 32, floorf((right - 110) / count));
    const float scale = std::clamp((step - 6) / groupWidth, 0.5f, 1.f);
    const float y = height() - 32;
    const auto& atlas = view.atlas_ref(gems ? Pickup::atlas : 0);
    auto* draw = ui::GetWindowDrawList();
    draw->AddCallback(ui::GetPlatformIO().DrawCallback_SetSamplerNearest, nullptr);
    for (usize i = 0; i < count; ++i) {
        const auto& group = groups[i];
        const float x = 110 + i * step;
        const float labelX = x + iconColumn * scale;
        const float lineY = gems ? y : y - 13;
        ui_sprite(atlas, group.sprite, x + 18 * scale, y, roundf((gems ? 48 : 36) * scale));
        text(labelX, lineY - labelSize * scale / 2, group.label, group.color, labelSize * scale);
        draw_count(roundf(labelX + countOffset * scale), lineY, group.current, group.total,
                   group.color, group.color, countSize * scale, roundf(countSide * scale));
        if (!gems)
            text(labelX, y + 4, group.status, skin.muted, gateSize * scale);
    }
    draw->AddCallback(ui::GetPlatformIO().DrawCallback_SetSamplerLinear, nullptr);
}

} // namespace

GameUI::GameUI(const IsometricView& iso, Editor& editor) : view(iso), scene(iso), editor(editor) {
    IMGUI_CHECKVERSION();
    ui::CreateContext();
    auto& io = ui::GetIO();
    io.IniFilename = nullptr;
    auto& platform = ui::GetPlatformIO();
#ifdef __EMSCRIPTEN__
    platform.Platform_GetClipboardTextFn = [](ImGuiContext*) -> const char* {
        static std::string pasted;
        const int size = EM_ASM_INT({ return lengthBytesUTF8(Module.pastedText || ""); });
        pasted.resize(size);
        EM_ASM({
            stringToUTF8(Module.pastedText || "", $0, $1);
            Module.pastedText = "";
        }, pasted.data(), size + 1);
        return pasted.c_str();
    };
    platform.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* text) {
        EM_ASM({ navigator.clipboard?.writeText(UTF8ToString($0)).catch(() => {}); }, text);
    };
#else
    platform.Platform_GetClipboardTextFn = [](ImGuiContext*) { return GetClipboardText(); };
    platform.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* text) { SetClipboardText(text); };
#endif
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    auto& style = ui::GetStyle();
    style.FontSizeBase = 18;
    style.WindowBorderSize = 0;
    style.WindowPadding = {0, 0};
    theme::apply(theme::load());
    if (util::cfg_string("Settings.Controls", "MOVEMENT", "WASD") == "WQAS")
        layout = MovementLayout::WQAS;
    if (util::cfg_string("Settings.Controls", "STEPS", "Free") == "Single")
        stepMode = StepMode::Single;
    globalTrack = LevelSet::global_track();
    musicEnabled = util::cfg_string("Settings.Audio", "MUSIC_ENABLED", "true") != "false";
    sfxEnabled = util::cfg_string("Settings.Audio", "SFX_ENABLED", "true") != "false";
    cleanFont = util::cfg_string("Settings.Fonts", "CLEAN_FONT", "false") == "true";
    theme::load_fonts();
#ifdef __EMSCRIPTEN__
    const char* glsl = "#version 300 es";
#else
    const char* glsl = "#version 330";
#endif
    if (!ImGui_ImplOpenGL3_Init(glsl))
        throw std::runtime_error("Cannot initialize ImGui renderer");
}

GameUI::~GameUI() {
    ImGui_ImplOpenGL3_Shutdown();
    ui::DestroyContext();
}

Command GameUI::home() {
    float cx = width() / 2, cy = height() / 2;
    int scale = std::max(1, std::min(16, int(std::min(width() / 50, height() / 64))));
    scene.draw(width(), height(), ui::GetIO().DeltaTime);
    logo(cx, cy - 24 * scale, scale);
    const float fontSize = std::clamp(2.f * scale, 16.f, 22.f);
    // Keep both captions legible as sprites move behind them.
    ui::PushFont(nullptr, fontSize);
    const auto caption = [](float x, float y, const char* value) {
        auto* draw = ui::GetWindowDrawList();
        x = roundf(x);
        y = roundf(y);
        for (int dy : {-1, 1})
            for (int dx : {-1, 1})
                draw->AddText({x + dx, y + dy}, skin.ink, value);
        draw->AddText({x, y}, skin.cream, value);
    };
    constexpr auto subtitle = "Isometric sokoban-like by magnetrwn.";
    caption(cx - ui::CalcTextSize(subtitle).x / 2, cy - 14 * scale, subtitle);
    caption(16, height() - fontSize - 16, build_label);
    ui::PopFont();
    float y = cy + 5 * scale;
    if (button("New Game", cx - 228, y, 218, 54, true))
        return Command::Browse;
    if (button("Level Editor", cx + 10, y, 218, 54))
        return Command::Edit;
    if (button("Options", cx - 228, y + 72, 218, 54))
        return Command::Options;
#ifdef __EMSCRIPTEN__
    if (button("Load/Save", cx + 10, y + 72, 218, 54))
        EM_ASM({ Module.openTransfers(); });
#else
    if (button("Exit", cx + 10, y + 72, 218, 54))
        return Command::Exit;
#endif
    return Command::None;
}

Command GameUI::options() {
    constexpr float keyWidth = 396, gap = 32, pad = 20;
    const float w = std::min(600.f, width() - keyWidth - gap - 2 * pad);
    const float x = roundf((width() - w - gap - keyWidth) / 2);
    const float top = roundf(height() / 2) - 232;
    const float left = x + pad, inner = w - 2 * pad;
    const float third = (inner - 2 * pad) / 3;
    const float choice = (inner - 100 - pad) / 2;
    const float first = left + 100, second = first + choice + pad;
    centered(x + w / 2, top - 40, "Options", skin.gold, 32);
    rect(x, top, w, 174, skin.panel);
    if (button(follow ? "Follow player ON" : "Follow player OFF", left, top + 16, third, 36))
        follow = !follow;
    if (button(stats ? "Show FPS ON" : "Show FPS OFF", left + third + pad, top + 16, third, 36))
        stats = !stats;
    if (button(cleanFont ? "Clean Font ON" : "Clean Font OFF", left + inner - third, top + 16, third, 36)) {
        cleanFont = !cleanFont;
        saveFailed = !util::save_settings("Settings.Fonts", {{"CLEAN_FONT", cleanFont ? "true" : "false"}});
    }

    auto select = [&](const char* key, auto& current, auto value, const char* name, float at, float y) {
        if (button(name, at, y, choice, 36, current == value) && current != value) {
            current = value;
            saveFailed = !util::save_settings("Settings.Controls", {{key, name}});
        }
    };
    text(left, top + 77, "Move", skin.cream);
    select("MOVEMENT", layout, MovementLayout::WASD, "WASD", first, top + 68);
    select("MOVEMENT", layout, MovementLayout::WQAS, "WQAS", second, top + 68);
    text(left, top + 129, "Steps", skin.cream);
    select("STEPS", stepMode, StepMode::Single, "Single", first, top + 120);
    select("STEPS", stepMode, StepMode::Free, "Free", second, top + 120);

    rect(x, top + 184, w, 104, skin.panel);
    auto colors = skin.settings;
    const float slider = (inner - 90 - 2 * pad) / 2;
    hue_slider("Base hue", left, top + 236, slider, colors.base.hue);
    hue_slider("Contrast hue", left + slider + pad, top + 236, slider, colors.contrast.hue);
    if (button("Reset", left + inner - 90, top + 218, 90, 36)) {
        colors.base.hue = theme::Settings{}.base.hue;
        colors.contrast.hue = theme::Settings{}.contrast.hue;
    }
    if (colors.base.hue != skin.settings.base.hue || colors.contrast.hue != skin.settings.contrast.hue) {
        theme::apply(colors);
        huesChanged = true;
    }
    if (huesChanged && (!ui::IsAnyItemActive() || IsKeyPressed(KEY_ESCAPE))) {
        saveFailed = !theme::save_hues(colors);
        huesChanged = false;
    }
    keymap(x + w + gap + keyWidth / 2, top + 214, layout);
    rect(x, top + 298, w, 148, skin.panel);
    text(left, top + 327, "Audio", skin.cream);
    bool audioChanged = false;
    auto toggle = [&](const char* label, bool& enabled, float at) {
        if (button(label, at, top + 318, choice, 36, enabled)) {
            enabled = !enabled;
            audioChanged = true;
        }
    };
    toggle("Music", musicEnabled, first);
    toggle("SFX", sfxEnabled, second);
    ui::SetCursorScreenPos({left, top + 376});
    ui::BeginChild("music options", {inner, 56});
    audioChanged |= music_ui::picker("Background music", globalTrack);
    ui::EndChild();
    if (audioChanged)
        saveFailed = !util::save_settings("Settings.Audio", {
            {"MUSIC_ENABLED", musicEnabled ? "true" : "false"},
            {"SFX_ENABLED", sfxEnabled ? "true" : "false"},
            {"MUSIC_TRACK", LevelSet::track_reference(globalTrack)}});
    const float backY = top + 472;
    if (saveFailed)
        centered(width() / 2, backY + 52, "Could not save settings to sokobox.ini", skin.gold, 15);
    return button("Back", width() / 2 - 160, backY, 320, 44, true) ? Command::Home : Command::None;
}

Command GameUI::replay_rows() {
    for (const auto& issue : replays.errors)
        ui::TextWrapped("%s", issue.c_str());
    if (replays.entries.empty()) {
        ui::TextWrapped("No replays yet. Complete a level and choose Save Replay.");
        return Command::None;
    }
    Command result = Command::None;
    ImGuiListClipper clipper;
    clipper.Begin(int(replays.entries.size()));
    while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const auto& entry = replays.entries[i];
            const auto& info = entry.info;
            ui::PushID(i);
            if (library_row(info.level + "  /  " + info.set, std::to_string(info.moves) + " moves",
                            clock_text(info.duration / 1000000))) {
                replayIndex = i;
                result = Command::Watch;
            }
            if (ui::IsItemHovered())
                ui::SetTooltip("%s / %s\n%s", info.set.c_str(), info.level.c_str(), GetFileName(entry.path.c_str()));
            ui::PopID();
        }
    }
    return result;
}

Command GameUI::levels(const LevelLibrary& library) {
    float cx = width() / 2, w = std::min(width() - 64, 680.f);
    if (button("Levels", cx - 180, 24, 172, 44, !replayTab) && replayTab) {
        replayTab = false;
        error.clear();
    }
    if (button("Replays", cx + 8, 24, 172, 44, replayTab) && !replayTab) {
        replayTab = true;
        error.clear();
        replays.scan();
    }
    rect(cx - w / 2 - 16, 86, w + 32, height() - 208, skin.panel);
    ui::SetCursorScreenPos({cx - w / 2, 102});
    Command result = Command::None;
    ui::BeginChild(replayTab ? "recordings" : "library", {w, height() - 240});
    if (replayTab) {
        result = replay_rows();
    } else {
        for (auto& message : library.errors)
            ui::TextWrapped("%s", message.c_str());
        for (usize i = 0; i < library.sets.size(); ++i) {
            const auto& set = library.sets[i];
            ui::PushID(int(i));
            if (i)
                ui::Dummy({0, 12});
            ui::TextColored(ImColor(skin.mint), "%s    /    %s", set.display_name().c_str(), set.author.c_str());
            if (!set.description.empty())
                ui::TextWrapped("%s", set.description.c_str());
            ui::Dummy({0, 4});
            for (const auto& level : set.levels) {
                ui::PushID(int(level.id));
                const auto title = std::to_string(level.id + 1) + "  /  " + level.name;
                const char* goal = !level.supported() ? "" : level.gem_goal() ? "Gems" : "Boxes";
                const std::string status = !level.valid        ? "Disabled"
                                           : !level.supported() ? "Unsupported goal"
                                           : level.timeout      ? clock_text(level.timeout)
                                                                : "No limit";
                ui::BeginDisabled(!level.playable());
                if (library_row(title, goal, status)) {
                    setIndex = i;
                    levelIndex = level.id;
                    result = Command::Load;
                }
                ui::EndDisabled();
                if (!level.description.empty() && ui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                    ui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10, 7});
                    ui::BeginTooltip();
                    ui::PushTextWrapPos(460);
                    ui::TextUnformatted(level.description.c_str());
                    ui::PopTextWrapPos();
                    ui::EndTooltip();
                    ui::PopStyleVar();
                }
                ui::PopID();
            }
            ui::PopID();
        }
    }
    ui::EndChild();
    ui::SetCursorScreenPos({cx - w / 2, height() - 126});
    ui::PushTextWrapPos(cx + w / 2);
    ui::TextColored(ImColor(skin.gold), "%s", error.c_str());
    ui::PopTextWrapPos();
    if (button("Back", cx - 90, height() - 72, 180, 40))
        result = Command::Home;
    return result;
}

Command GameUI::hud(const Puzzle& p) {
    float w = width(), h = height();
    rect(0, 0, w, 64, skin.panel);
    rect(0, 62, w, 3, skin.ink);
    rect(0, h - 67, w, 67, skin.panel);
    rect(0, h - 67, w, 3, skin.ink);
    auto* draw = ui::GetWindowDrawList();
    const float titleEnd = item_bar(p, view, w - 516);
    draw->PushClipRect({0, 0}, {titleEnd, 60}, true);
    text(18, 20, p.watching() ? "Replay  /  " + p.info.name : p.info.name, skin.gold, 22);
    draw->PopClipRect();
    char clock[64];
    int seconds = p.info.timeout ? int(ceil(p.info.timeout - p.elapsed)) : int(p.elapsed);
    snprintf(clock, sizeof(clock), "%s %02d:%02d", p.info.timeout ? "Left" : "Time", seconds / 60,
             seconds % 60);
    text(w - 505, 22, "Moves " + std::to_string(p.moves), skin.cream);
    text(w - 382, 22, clock, p.info.timeout && seconds < 15 ? skin.gold : skin.cream);
    if (button("Restart", w - 230, 12, 104, 36) || IsKeyPressed(KEY_R))
        return Command::Restart;
    if (p.watching() && button("Replays", w - 110, 12, 92, 36))
        return Command::Browse;
    if (!p.watching() && button(testing ? "Editor" : "Menu", w - 110, 12, 92, 36))
        return testing ? Command::Edit : Command::Home;
    const float countSize = std::min(17.f, 44.f / std::to_string(p.targets()).size());
    constexpr float split = 50;
    // Center over the visible number and square, excluding the number's left padding.
    const float numberWidth = text_width(std::to_string(p.progress()).c_str(), countSize);
    const float labelCenter = split + (countSide - numberWidth) / 4;
    centered(labelCenter, h - 57, p.info.gem_goal() ? "Gems" : "Boxes", skin.cream, 17);
    draw_count(split, h - 21, p.progress(), p.targets(), skin.cream, skin.gold, countSize);
    const float undoX = w - 206;
    goal_counts(p, view, countSize, undoX - 14);
    if (p.watching()) {
        if (!p.finished()) {
            if (button(paused ? "Resume" : "Pause", undoX, h - 52, 86, 36) || IsKeyPressed(KEY_SPACE))
                paused = !paused;
            const std::string speed = std::to_string(playbackSpeed) + "x";
            if (button(speed.c_str(), w - 104, h - 52, 86, 36))
                playbackSpeed = playbackSpeed == 8 ? 1 : playbackSpeed * 2;
        }
    } else {
        if (button("Undo", undoX, h - 52, 86, 36, false, p.can_undo()) ||
            (p.can_undo() && IsKeyPressed(KEY_Z)))
            return Command::Undo;
        const bool hasHint = !p.info.hint.empty();
        if (button(hint ? "Hide" : "Hint", w - 104, h - 52, 86, 36, false, hasHint) ||
            (hasHint && IsKeyPressed(KEY_H)))
            hint = !hint;
        if (hasHint && hint) {
            rect(0, h - 136, w, 69, skin.ink);
            ui::SetCursorScreenPos({20, h - 124});
            ui::PushTextWrapPos(w - 20);
            ui::TextWrapped("%s", p.info.hint.c_str());
            ui::PopTextWrapPos();
        }
    }
    if (stats)
        text(16, 78,
             std::to_string(GetFPS()) + " FPS" + (p.world.batch_statics_debug() ? "  F9 reference" : ""),
             skin.cream);
    if (p.finished()) {
        rect(0, 65, w, h - 132, skin.overlay);
        float cx = w / 2, cy = h / 2;
        const bool save = p.solved && !p.watching();
        const float half = save ? 144 : 108;
        rect(cx - 212, cy - half, 424, half * 2, skin.ink);
        rect(cx - 208, cy - half + 4, 416, half * 2 - 8, skin.panel);
        cy -= half - 108;
        centered(cx, cy - 73, p.watching() ? "Replay complete" : p.solved ? "Level clear!" : "Time's up",
                 skin.gold, 32);
        centered(cx, cy - 22, std::to_string(p.moves) + " moves", skin.cream);
        ui::PushID("level-result");
        const bool store = save && button(replaySaved ? "Replay saved" : "Save Replay",
                                          cx - 170, cy + 30, 160, 44, false, !replaySaved);
        const char* back = p.watching() ? "Replays" : testing ? "Editor" : save ? "Back" : "Levels";
        const bool leave = button(back, cx + 10, cy + 30, 160, 44);
        const bool primary = save
            ? button(testing ? "Retry" : "Continue", cx - 170, cy + 90, 340, 44, true)
            : button(p.watching() ? "Replay again" : "Retry", cx - 170, cy + 30, 160, 44, true);
        ui::PopID();
        if (!error.empty()) centered(cx, cy + 143, error, skin.gold, 16);
        if (store) return Command::SaveReplay;
        if (primary) return save && !testing ? Command::Next : Command::Restart;
        if (leave) return testing ? Command::Edit : Command::Browse;
    }
    return Command::None;
}

Command GameUI::draw(const LevelLibrary& library, const Puzzle* puzzle) {
    rlDrawRenderBatchActive();
    // Load optional faces between frames while the atlas is unlocked.
    if (cleanFont && !theme::fonts.regular)
        theme::load_clean_fonts();
    const bool compact = screen == Screen::Play || screen == Screen::Edit;
    ui::GetIO().FontDefault = cleanFont ? (compact ? theme::fonts.condensed : theme::fonts.regular)
                                       : theme::fonts.mono;
    frame_input();
    ui::SetNextWindowPos({0, 0});
    ui::SetNextWindowSize({width(), height()});
    const char* pages[] = {"Main", "Levels", "Options", "Game", "Editor"};
    ui::Begin(pages[int(screen)], nullptr,
              ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
                  ImGuiWindowFlags_NoScrollWithMouse);
    if (screen != Screen::Play && screen != Screen::Edit)
        backdrop();
    Command command = Command::None;
    switch (screen) {
    case Screen::Main:
        command = home();
        break;
    case Screen::Options:
        command = options();
        break;
    case Screen::Levels:
        command = levels(library);
        break;
    case Screen::Edit: {
        auto action = editor.draw();
        if (action == Editor::Action::Home)
            command = Command::Home;
        if (action == Editor::Action::Test)
            command = Command::Test;
        break;
    }
    case Screen::Play:
        command = hud(*puzzle);
        break;
    }
    if (IsKeyPressed(KEY_ESCAPE) && screen != Screen::Main && screen != Screen::Edit)
        command = puzzle && puzzle->watching() ? Command::Browse : testing ? Command::Edit : Command::Home;
    ui::End();
    ui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ui::GetDrawData());
    SetMouseCursor(ui::GetMouseCursor() == ImGuiMouseCursor_Hand ? MOUSE_CURSOR_POINTING_HAND
                                                                 : MOUSE_CURSOR_DEFAULT);
    return command;
}
