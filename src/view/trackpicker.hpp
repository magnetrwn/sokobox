#pragma once
#include "levelset.hpp"
#include <imgui.h>

namespace music_ui {
constexpr ImU32 defaultTrackColor = IM_COL32(255, 181, 101, 255);

// Options lists only shared music. Levelset and level selectors also
// include the draft's own tracks, using the same stable IDs as the Sequencer.
inline bool picker(const char* label, int& selection, const LevelSet* set = nullptr) {
    namespace ui = ImGui;
    const auto* selected = set ? set->track(selection) : LevelSet::default_track(selection);
    int previous = selection;
    ui::PushID(label);
    ui::TextUnformatted(label);
    ui::SetNextItemWidth(-1);
    if (ui::BeginCombo("##music", selected ? selected->name.c_str() : "No track")) {
        if (ui::Selectable("No track", selection < 0))
            selection = -1;
        auto list = [&](const LevelSet::Tracks& tracks) {
            for (const auto& [id, track] : tracks) {
                ui::PushID(id);
                if (ui::Selectable(track.name.c_str(), selection == id))
                    selection = id;
                if (ui::IsItemHovered())
                    ui::SetTooltip("%s\n%s", track.name.c_str(), track.author.c_str());
                if (selection == id)
                    ui::SetItemDefaultFocus();
                ui::PopID();
            }
        };
        ui::PushStyleColor(ImGuiCol_Text, defaultTrackColor);
        list(LevelSet::default_tracks());
        ui::PopStyleColor();
        if (set)
            list(set->tracks);
        ui::EndCombo();
    }
    ui::PopID();
    return previous != selection;
}
} // namespace music_ui
