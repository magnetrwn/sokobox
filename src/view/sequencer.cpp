#include "editor.hpp"
#include "trackpicker.hpp"
#include "audio/audiomanager.hpp"
#include "theme.hpp"
#include <misc/cpp/imgui_stdlib.h>
#include <cstdio>

namespace {
namespace ui = ImGui;
using theme::skin;
constexpr ImU32 warning = IM_COL32(255, 119, 105, 255);

constexpr float buttonHeight = 34;

void meter(float width, const char* label, float fraction, const char* value, bool alert) {
    const auto origin = ui::GetCursorScreenPos();
    const float height = ui::GetTextLineHeight();
    const float left = origin.x + ui::CalcTextSize("Mem").x + 12;
    const float right = origin.x + width - ui::CalcTextSize("8192 / 8192 KiB").x - 12;
    auto* draw = ui::GetWindowDrawList();
    draw->AddText({left - 12 - ui::CalcTextSize(label).x, origin.y}, skin.cream, label);
    draw->AddRectFilled({left, origin.y + 2}, {right, origin.y + height - 2}, skin.ink);
    const float fill = roundf((right - left) * std::clamp(fraction, 0.f, 1.f));
    if (fill > 0)
        draw->AddRectFilled({left, origin.y + 2}, {left + fill, origin.y + height - 2},
                            alert ? warning : skin.mint);
    draw->AddText({right + 12, origin.y}, alert ? warning : skin.cream, value);
    ui::Dummy({width, height});
}

void meters(const audio::TrackPlayer& music, float width) {
    constexpr int budget = audio::Bytebeat::budgetMs;
    char value[64];
#ifdef __EMSCRIPTEN__
    const int queued = music.queued_blocks();
    std::snprintf(value, sizeof(value), "%d / 4 blocks", queued);
    meter(width, "Buf", queued / 4.f, value, music.playing() && queued < 2);
#else
    constexpr auto limit = audio::Bytebeat::memoryLimit;
    const auto used = music.memory_used();
    std::snprintf(value, sizeof(value), "%zu / %zu KiB", (used + 1023) / 1024, limit / 1024);
    const float fraction = float(used) / limit;
    meter(width, "Mem", fraction, value, fraction >= 0.85f || music.error().find("memory") != std::string::npos);
#endif
    std::snprintf(value, sizeof(value), "%.2f / %d ms", music.block_ms(), budget);
    const float cpu = music.block_ms() / budget;
    meter(width, "CPU", cpu, value, cpu >= 0.85f);
}

void waveform(const audio::TrackPlayer& music, float height) {
    auto* draw = ui::GetWindowDrawList();
    const auto origin = ui::GetCursorScreenPos();
    const float width = ui::GetContentRegionAvail().x;
    const float middle = origin.y + height / 2;
    draw->AddRectFilled(origin, {origin.x + width, origin.y + height}, skin.ink);
    draw->AddLine({origin.x, middle}, {origin.x + width, middle}, skin.line);
    if (music.active()) {
        const auto& samples = music.waveform();
        for (size_t i = 0; i < samples.size(); ++i)
            draw->PathLineTo({origin.x + i * (width - 1) / (samples.size() - 1),
                              middle - samples[i] * (height / 2 - 5)});
        draw->PathStroke(skin.gold, 1.5f);
    }
    ui::Dummy({width, height});
}
} // namespace

void Editor::track_controls(audio::Track& track) {
    const bool readOnly = selectedTrack >= LevelSet::defaultBase;
    const auto flags = readOnly ? ImGuiInputTextFlags_ReadOnly : ImGuiInputTextFlags_None;
    const float width = ui::GetContentRegionAvail().x;
    ui::TextColored(ImColor(skin.mint), "Track name");
    ui::SameLine(width * 0.55f);
    ui::TextColored(ImColor(skin.mint), "Author");
    ui::SetNextItemWidth(width * 0.55f - 10);
    ui::InputText("##name", &track.name, flags);
    ui::SameLine(width * 0.55f);
    ui::SetNextItemWidth(-1);
    ui::InputText("##author", &track.author, flags);
    ui::TextColored(ImColor(skin.mint), "Description");
    ui::SetNextItemWidth(-1);
    ui::InputText("##description", &track.description, flags);

    ui::BeginDisabled(readOnly);
    ui::SetNextItemWidth(width * 0.26f);
    int mode = int(track.mode);
    bool changed = ui::Combo("##mode", &mode, "Unsigned\0Signed\0Float\0");
    track.mode = audio::Mode(mode);
    ui::SameLine();
    ui::SetNextItemWidth(width * 0.28f);
    changed |= ui::InputInt("Hz", &track.rate, 1000, 8000);
    track.rate = std::clamp(track.rate, 1, audio::maxRate);
    ui::SameLine();
    ui::SetNextItemWidth(-1);
    if (ui::SliderInt("##volume", &track.volume, 0, 100, "Volume %d%%", ImGuiSliderFlags_AlwaysClamp))
        music->volume(track.volume);
    ui::EndDisabled();

    ui::Dummy({0, 4});
    ui::TextColored(ImColor(skin.mint), "Expression");
    const float gap = ui::GetStyle().ItemSpacing.y;
    const float meterHeight = 2 * ui::GetTextLineHeight() + gap;
    const auto& error = trackError.empty() ? music->error() : trackError;
    const auto& message = error.empty() ? status : error;
    const float reserved = meterHeight + 2 * gap +
                           (message.empty() ? 0.f : ui::GetTextLineHeightWithSpacing());
    const float remaining = std::max(160.f, ui::GetContentRegionAvail().y - reserved);
    const float waveHeight = std::clamp(roundf(remaining * 0.34f), 64.f, 150.f);
    ui::PushFont(theme::fonts.mono, 0);
    changed |= ui::InputTextMultiline("##expression", &track.source, {-1, remaining - waveHeight},
                                      flags | ImGuiInputTextFlags_WordWrap);
    ui::PopFont();
    if (changed || refreshTrack) {
        refreshTrack = false;
        trackError.clear();
        if (!music->active())
            music->stop();
        music->validate({{selectedTrack, track}});
    }
    if (pendingTrackAction == TrackAction::None) {
        if (auto result = music->validation()) {
            trackError = result->error;
            if (trackError.empty() && music->active()) {
                const bool paused = !music->playing();
                music->play(track, music->position());
                music->pause(paused);
            }
        }
    }

    waveform(*music, waveHeight);

    constexpr float seekWidth = 170;
    const float seekX = width - seekWidth - ui::CalcTextSize("t =").x - ui::GetStyle().ItemSpacing.x;
    const float seekY = ui::GetCursorPosY() + roundf((meterHeight - ui::GetFrameHeight()) / 2);
    ui::BeginGroup();
    meters(*music, seekX - 24);
    ui::SetCursorPos({seekX, seekY});
    ui::AlignTextToFramePadding();
    ui::TextUnformatted("t =");
    ui::SameLine();
    if (music->playing())
        seek = music->position();
    ui::SetNextItemWidth(seekWidth);
    const auto seekFlags = music->playing() ? ImGuiInputTextFlags_ReadOnly : ImGuiInputTextFlags_None;
    if (ui::InputScalar("##seek", ImGuiDataType_U64, &seek, nullptr, nullptr, nullptr, seekFlags))
        music->stop();
    ui::EndGroup();
    if (!message.empty()) {
        ui::PushTextWrapPos(0);
        ui::TextColored(ImColor(warning), "%s", message.c_str());
        ui::PopTextWrapPos();
    }
}

void Editor::playback_controls(const audio::Track& track, float width, float footer) {
    constexpr float buttonWidth = 100;
    const float controlsWidth = 3 * buttonWidth + 2 * ui::GetStyle().ItemSpacing.x;
    ui::SetCursorScreenPos({roundf((width - controlsWidth) / 2), footer});
    if (!music->is_enabled()) {
        ui::TextColored(ImColor(skin.muted), "Music is off in Options");
        return;
    }
    auto play = [&](uint64_t t) {
        seek = t;
        if (!music->play(track, t))
            status = "Audio device unavailable.";
    };
    ui::BeginDisabled(!trackError.empty() && !music->active());
    if (ui::Button(music->playing() ? "Pause" : "Play", {buttonWidth, buttonHeight})) {
        if (music->active())
            music->pause(music->playing());
        else
            play(seek);
    }
    ui::EndDisabled();
    ui::SameLine();
    if (ui::Button("Stop", {buttonWidth, buttonHeight})) {
        music->stop();
        seek = 0;
    }
    ui::SameLine();
    ui::BeginDisabled(!trackError.empty());
    if (ui::Button("Restart", {buttonWidth, buttonHeight}))
        play(0);
    ui::EndDisabled();
}

int Editor::first_track() const {
    if (!draft.tracks.empty())
        return draft.tracks.begin()->first;
    const auto& defaults = LevelSet::default_tracks();
    return defaults.empty() ? -1 : defaults.begin()->first;
}

void Editor::sequencer() {
    const auto size = ui::GetIO().DisplaySize;
    const float side = std::min(280.f, size.x * 0.26f);
    const float bottom = size.y - 76;
    const float footer = bottom + 20;
    const float manageHeight = 4 * buttonHeight + 3 * ui::GetStyle().ItemSpacing.y;
    auto& tracks = draft.tracks;
    ui::BeginDisabled(pendingTrackAction != TrackAction::None);
    auto select_track = [&](int id) {
        music->stop();
        seek = 0;
        selectedTrack = id;
        savedDefault = -1;
        refreshTrack = true;
        trackError.clear();
        status.clear();
    };

    ui::SetCursorScreenPos({24, 20});
    ui::TextColored(ImColor(skin.gold), "Sequencer");
    ui::SetCursorScreenPos({24, 66});
    ui::BeginChild("tracks", {side - 36, bottom - manageHeight - 78});
    ui::TextColored(ImColor(skin.mint), "Tracks");
    auto list = [&](const LevelSet::Tracks& bank) {
        for (const auto& [id, track] : bank) {
            ui::PushID(id);
            if (ui::Selectable(track.name.empty() ? "(untitled)" : track.name.c_str(), id == selectedTrack,
                               0, {0, 34}))
                select_track(id);
            if (id == selectedTrack && scrollToTrack)
                ui::SetScrollHereY();
            if (ui::IsItemHovered())
                ui::SetTooltip("%s\n%s", track.name.c_str(), track.author.c_str());
            ui::PopID();
        }
    };
    ui::PushStyleColor(ImGuiCol_Text, music_ui::defaultTrackColor);
    list(LevelSet::default_tracks());
    ui::PopStyleColor();
    list(tracks);
    scrollToTrack = false;
    ui::EndChild();
    ui::SetCursorScreenPos({24, bottom - manageHeight});
    ui::BeginChild("manage", {side - 36, manageHeight});
    bool create = ui::Button("New track", {-1, buttonHeight});
    ui::BeginDisabled(selectedTrack < 0);
    bool duplicate = ui::Button("Duplicate", {-1, buttonHeight});
    ui::EndDisabled();
    ui::BeginDisabled(selectedTrack < 0 || selectedTrack >= LevelSet::defaultBase);
    bool makeDefault = ui::Button(pendingTrackAction == TrackAction::MakeDefault ? "Checking..." : "Make Default",
                                  {-1, buttonHeight});
    if (ui::IsItemHovered())
        ui::SetTooltip("Save a read-only copy in sokobox.ini immediately.");
    bool remove = ui::Button("Delete", {-1, buttonHeight});
    ui::EndDisabled();
    if (create || duplicate) {
        int id = 0;
        while (tracks.count(id))
            ++id;
        auto& next = tracks[id];
        if (duplicate) {
            next = *draft.track(selectedTrack);
            next.name += " (copy)";
        } else {
            next.name = "Track " + std::to_string(id + 1);
        }
        select_track(id);
        scrollToTrack = true;
    }
    if (remove) {
        if (draft.music == selectedTrack)
            draft.music = -1;
        for (auto& level : draft.levels)
            if (level.track == selectedTrack)
                level.track = -1;
        tracks.erase(selectedTrack);
        select_track(first_track());
    }
    ui::EndChild();

    audio::Track* selected = nullptr;
    if (selectedTrack >= LevelSet::defaultBase) {
        ui::SetCursorScreenPos({side + 18, 20});
        ui::TextColored(ImColor(music_ui::defaultTrackColor),
                        "Orange tracks are read-only defaults. Duplicate to edit.");
        if (refreshTrack)
            defaultPreview = *draft.track(selectedTrack);
        selected = &defaultPreview;
    } else if (selectedTrack >= 0) {
        selected = &tracks.at(selectedTrack);
        if (savedDefault >= 0) {
            ui::SetCursorScreenPos({side + 18, 20});
            ui::TextColored(ImColor(skin.mint), "Saved a copy as Set.Tracks.%d in sokobox.ini.", savedDefault);
        }
    }

    ui::GetWindowDrawList()->AddRectFilled({side, 48}, {size.x - 20, bottom}, skin.panel);
    ui::SetCursorScreenPos({side + 18, 66});
    ui::BeginChild("composition", {size.x - side - 56, bottom - 84});
    if (selected) {
        ui::PushID(selectedTrack);
        track_controls(*selected);
        ui::PopID();
    } else {
        ui::TextWrapped("Choose New track to start with a Bytebeat expression. Assign music to each level in Settings.");
    }
    ui::EndChild();

    ui::SetCursorScreenPos({24, footer});
    bool cancel = ui::Button("Cancel", {116, buttonHeight}) || IsKeyPressed(KEY_ESCAPE);
    if (selected)
        playback_controls(*selected, size.x, footer);
    ui::SetCursorScreenPos({size.x - 164, footer});
    ui::PushStyleColor(ImGuiCol_Button, skin.gold);
    ui::PushStyleColor(ImGuiCol_Text, skin.navy);
    bool apply = ui::Button(pendingTrackAction == TrackAction::Apply ? "Checking..." : "Apply", {144, buttonHeight});
    ui::PopStyleColor(2);
    ui::EndDisabled();
    if (makeDefault) {
        savedDefault = -1;
        music->validate({{selectedTrack, *selected}});
        pendingTrackAction = TrackAction::MakeDefault;
    } else if (apply) {
        for (const auto& [id, track] : tracks) {
            if (track.name.find_first_not_of(" \t") == std::string::npos) {
                select_track(id);
                status = "Enter a track name.";
                return;
            }
        }
        if (!tracks.empty()) {
            music->validate(tracks);
            pendingTrackAction = TrackAction::Apply;
        }
    }
    if (pendingTrackAction != TrackAction::None) {
        auto result = music->validation();
        if (!result)
            return;
        const auto action = pendingTrackAction;
        pendingTrackAction = TrackAction::None;
        if (!result->error.empty()) {
            select_track(result->id);
            refreshTrack = false;
            trackError = result->error;
            return;
        }
        if (action == TrackAction::MakeDefault) {
            try {
                savedDefault = LevelSet::append_default_track(*selected);
                status.clear();
                scrollToTrack = true;
            } catch (const std::runtime_error& error) {
                status = error.what();
            }
            return;
        }
        apply = true;
    }
    if (apply) {
        set = std::move(draft);
        dirty = true;
    }
    if (cancel || apply) {
        music->stop();
        status.clear();
        page = Page::Board;
    }
}
