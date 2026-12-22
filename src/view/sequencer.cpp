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

void memory_meter(audio::TrackPlayer& music) {
    constexpr auto limit = audio::Bytebeat::memoryLimit;
    const auto used = music.memory_used();
    const float fraction = float(used) / limit;
    char label[64];
    std::snprintf(label, sizeof(label), "%zu / %zu KiB", (used + 1023) / 1024, limit / 1024);
    ui::TextUnformatted("Mem");
    ui::SameLine();
    const bool alert = fraction >= 0.85f || !music.error().empty();
    ui::PushStyleColor(ImGuiCol_PlotHistogram, alert ? warning : skin.mint);
    ui::ProgressBar(fraction, {ui::GetContentRegionAvail().x - 202, 16}, "");
    ui::PopStyleColor();
    ui::SameLine();
    ui::TextColored(ImColor(alert ? warning : skin.cream), "%s", label);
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
    ui::SameLine();
    ui::TextColored(ImColor(skin.muted), "  t = sample index    rate = Hz    PI = 3.14159...");
    float remaining = std::max(248.f, ui::GetContentRegionAvail().y - 126);
    changed |= ui::InputTextMultiline("##expression", &track.source, {-1, remaining * 0.55f},
                                      flags | ImGuiInputTextFlags_WordWrap);
    if (changed || refreshTrack) {
        refreshTrack = false;
        trackError.clear();
        if (!music->active())
            music->stop();
        music->validate({{selectedTrack, track}});
    }
    if (!applyingTracks) {
        if (auto result = music->validation()) {
            trackError = result->error;
            if (trackError.empty() && music->active()) {
                const bool paused = !music->playing();
                music->play(track, music->position());
                music->pause(paused);
            }
        }
    }

    waveform(*music, remaining * 0.45f);
    memory_meter(*music);
    auto play = [&](uint64_t t) {
        seek = t;
        if (!music->play(track, t))
            status = "Audio device unavailable.";
    };
    ui::BeginDisabled(!trackError.empty() && !music->active());
    if (ui::Button(music->playing() ? "Pause" : "Play", {90, 34})) {
        if (music->active())
            music->pause(music->playing());
        else
            play(seek);
    }
    ui::EndDisabled();
    ui::SameLine();
    if (ui::Button("Stop", {90, 34})) {
        music->stop();
        seek = 0;
    }
    ui::SameLine();
    ui::BeginDisabled(!trackError.empty());
    if (ui::Button("Restart", {100, 34}))
        play(0);
    ui::EndDisabled();
    ui::SameLine();
    ui::TextUnformatted(" t = ");
    ui::SameLine();
    if (music->playing()) {
        seek = music->position();
        ui::TextColored(ImColor(skin.gold), "%llu", (unsigned long long)seek);
    } else {
        ui::SetNextItemWidth(170);
        if (ui::InputScalar("##seek", ImGuiDataType_U64, &seek) && music->active())
            music->stop();
    }
    const auto& error = trackError.empty() ? music->error() : trackError;
    ui::TextColored(ImColor(warning), "%s", error.c_str());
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
    auto& tracks = draft.tracks;
    ui::BeginDisabled(applyingTracks);
    auto select_track = [&](int id) {
        music->stop();
        seek = 0;
        selectedTrack = id;
        refreshTrack = true;
        trackError.clear();
        status.clear();
    };

    ui::SetCursorScreenPos({24, 20});
    ui::TextColored(ImColor(skin.gold), "Sequencer");
    ui::SameLine(side + 18);
    ui::TextColored(ImColor(music_ui::defaultTrackColor), "Orange tracks are read-only defaults. Duplicate to edit.");
    ui::SetCursorScreenPos({24, 66});
    ui::BeginChild("tracks", {side - 36, size.y - 288});
    ui::TextColored(ImColor(skin.mint), "Tracks");
    auto list = [&](const LevelSet::Tracks& bank) {
        for (const auto& [id, track] : bank) {
            ui::PushID(id);
            if (ui::Selectable(track.name.empty() ? "(untitled)" : track.name.c_str(), id == selectedTrack,
                               0, {0, 34}))
                select_track(id);
            if (ui::IsItemHovered())
                ui::SetTooltip("%s\n%s", track.name.c_str(), track.author.c_str());
            ui::PopID();
        }
    };
    ui::PushStyleColor(ImGuiCol_Text, music_ui::defaultTrackColor);
    list(LevelSet::default_tracks());
    ui::PopStyleColor();
    list(tracks);
    ui::EndChild();
    ui::SetCursorScreenPos({24, size.y - 210});
    ui::BeginChild("manage", {side - 36, 124});
    bool create = ui::Button("New track", {-1, 34});
    ui::BeginDisabled(selectedTrack < 0);
    bool duplicate = ui::Button("Duplicate", {-1, 34});
    ui::EndDisabled();
    ui::BeginDisabled(selectedTrack < 0 || selectedTrack >= LevelSet::defaultBase);
    bool remove = ui::Button("Delete", {-1, 34});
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

    ui::GetWindowDrawList()->AddRectFilled({side, 48}, {size.x - 20, size.y - 76}, skin.panel);
    ui::SetCursorScreenPos({side + 18, 66});
    ui::BeginChild("composition", {size.x - side - 56, size.y - 154});
    if (selectedTrack < 0) {
        ui::TextWrapped("Choose New track to start with a Bytebeat expression. Assign music to each level in Settings.");
    } else {
        ui::PushID(selectedTrack);
        if (selectedTrack >= LevelSet::defaultBase) {
            if (refreshTrack)
                defaultPreview = *draft.track(selectedTrack);
            track_controls(defaultPreview);
        } else {
            track_controls(tracks.at(selectedTrack));
        }
        ui::PopID();
    }
    ui::EndChild();

    ui::SetCursorScreenPos({24, size.y - 56});
    bool cancel = ui::Button("Cancel", {116, 34}) || IsKeyPressed(KEY_ESCAPE);
    ui::SameLine();
    ui::TextColored(ImColor(skin.gold), "%s", status.c_str());
    ui::SetCursorScreenPos({size.x - 164, size.y - 56});
    ui::PushStyleColor(ImGuiCol_Button, skin.gold);
    ui::PushStyleColor(ImGuiCol_Text, skin.navy);
    bool apply = ui::Button(applyingTracks ? "Checking..." : "Apply", {144, 34});
    ui::PopStyleColor(2);
    ui::EndDisabled();
    if (apply) {
        for (const auto& [id, track] : tracks) {
            if (track.name.find_first_not_of(" \t") == std::string::npos) {
                select_track(id);
                status = "Enter a track name.";
                return;
            }
        }
        if (!tracks.empty()) {
            music->validate(tracks);
            applyingTracks = true;
        }
    }
    if (applyingTracks) {
        auto result = music->validation();
        if (!result)
            return;
        applyingTracks = false;
        if (!result->error.empty()) {
            select_track(result->id);
            refreshTrack = false;
            trackError = result->error;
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
