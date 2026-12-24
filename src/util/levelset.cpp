#include "levelset.hpp"
#include "util.hpp"

namespace {
using Section = inipp::Ini<char>::Section;

std::string required(const Section& fields, const std::string& key) {
    auto entry = fields.find(key);
    if (entry == fields.end() || entry->second.empty())
        throw std::runtime_error("Missing " + key);
    return entry->second;
}

usize parse_number(const std::string& text, const std::string& key) {
    if (text.empty() || text.size() > 9 || text.find_first_not_of("0123456789") != std::string::npos)
        throw std::runtime_error("Invalid " + key);
    return std::stoul(text);
}

usize number(const Section& fields, const std::string& key) {
    return parse_number(required(fields, key), key);
}

int track_id(const std::string& ref) {
    if (ref == "none")
        return -1;
    const std::string prefix = "default:";
    if (ref.compare(0, prefix.size(), prefix) == 0)
        return LevelSet::defaultBase + int(parse_number(ref.substr(prefix.size()), "music track"));
    return int(parse_number(ref, "music track"));
}

LevelSet::Tracks read_tracks(const inipp::Ini<char>& ini, int base) {
    LevelSet::Tracks tracks;
    for (const auto& [key, fields] : ini.sections) {
        const std::string prefix = "Set.Tracks.";
        if (key.compare(0, prefix.size(), prefix) != 0)
            continue;
        auto id = key.substr(prefix.size());
        if (id.empty() || id.size() > 9 || id.find_first_not_of("0123456789") != std::string::npos)
            throw std::runtime_error("Invalid track ID");
        auto& track = tracks[base + std::stoi(id)];
        track.name = required(fields, "TRACK_NAME");
        if (fields.count("TRACK_AUTHOR"))
            track.author = fields.at("TRACK_AUTHOR");
        if (fields.count("TRACK_DESCRIPTION"))
            track.description = fields.at("TRACK_DESCRIPTION");
        const auto text = required(fields, "TRACK_EXPRESSION");
        track.source.clear();
        for (size_t i = 0; i < text.size(); ++i) {
            if (text[i] == '\\' && (text[i + 1] == 'n' || text[i + 1] == '\\'))
                track.source += text[++i] == 'n' ? '\n' : '\\';
            else
                track.source += text[i];
        }
        auto mode = required(fields, "TRACK_MODE");
        if (mode == "signed")
            track.mode = audio::Mode::Signed;
        else if (mode == "float")
            track.mode = audio::Mode::Float;
        else if (mode != "unsigned")
            throw std::runtime_error("Invalid track mode");
        track.rate = number(fields, "TRACK_SAMPLE_RATE");
        track.volume = number(fields, "TRACK_VOLUME");
        if (!track.rate || track.rate > audio::maxRate || track.volume > 100)
            throw std::runtime_error("Invalid track rate or volume");
    }
    return tracks;
}

LevelSet::Tracks load_defaults() {
    inipp::Ini<char> ini;
    std::ifstream input(SETTINGS_FILE);
    ini.parse(input);
#ifdef __EMSCRIPTEN__
    // IDBFS may contain an older snapshot of the shipped library. Keep only
    // user additions from that snapshot and take bundled songs from this build.
    inipp::Ini<char> bundled;
    std::ifstream package("/sokobox.ini");
    bundled.parse(package);
    for (const auto& [key, section] : ini.sections)
        if (section.count("TRACK_LOCAL"))
            bundled.sections[key] = section;
    return read_tracks(bundled, LevelSet::defaultBase);
#else
    return read_tracks(ini, LevelSet::defaultBase);
#endif
}

LevelSet::Tracks& default_library() {
    static LevelSet::Tracks defaults = [] {
        try {
            return load_defaults();
        } catch (const std::runtime_error& e) {
            TraceLog(LOG_WARNING, "Ignoring default music library: %s", e.what());
            return LevelSet::Tracks{};
        }
    }();
    return defaults;
}
} // namespace

util::ConfigValues LevelSet::track_fields(const audio::Track& track) {
    util::ConfigValues section;
    const auto first = track.name.find_first_not_of(" \t");
    if (first == std::string::npos || track.name.find_first_of("\r\n") != std::string::npos)
        throw std::runtime_error("Enter a track name.");
    section["TRACK_NAME"] = track.name.substr(first, track.name.find_last_not_of(" \t") - first + 1);
    section["TRACK_AUTHOR"] = track.author;
    section["TRACK_DESCRIPTION"] = track.description;
    section["TRACK_MODE"] = track.mode == audio::Mode::Float ? "float" :
                            track.mode == audio::Mode::Signed ? "signed" : "unsigned";
    section["TRACK_SAMPLE_RATE"] = std::to_string(track.rate);
    section["TRACK_VOLUME"] = std::to_string(track.volume);
    auto& text = section["TRACK_EXPRESSION"];
    for (char ch : track.source) {
        if (ch == '\n')
            text += "\\n";
        else if (ch == '\\')
            text += "\\\\";
        else if (ch != '\r')
            text += ch;
    }
    return section;
}

const LevelSet::Tracks& LevelSet::default_tracks() {
    return default_library();
}

int LevelSet::append_default_track(const audio::Track& track) {
    auto fields = track_fields(track);
    // Re-read the file in case another track was added while the editor was open.
    std::ifstream input(SETTINGS_FILE);
    inipp::Ini<char> ini;
    ini.parse(input);
    input.close();
    auto stored = read_tracks(ini, defaultBase);
    const auto& library = default_tracks();
    int next = stored.empty() ? defaultBase : stored.rbegin()->first + 1;
    if (!library.empty())
        next = std::max(next, library.rbegin()->first + 1);
    const int index = next - defaultBase;
    if (index >= defaultBase)
        throw std::runtime_error("No default track IDs available.");
#ifdef __EMSCRIPTEN__
    fields["TRACK_LOCAL"] = "true";
#endif
    if (!util::save_settings("Set.Tracks." + std::to_string(index), std::move(fields)))
        throw std::runtime_error("Could not save the track to sokobox.ini.");
    default_library().emplace(next, track);
    return index;
}

std::string LevelSet::track_reference(int id) {
    if (id < 0)
        return "none";
    return id >= defaultBase ? "default:" + std::to_string(id - defaultBase) : std::to_string(id);
}

int LevelSet::global_track() {
    try {
        const int id = track_id(util::cfg_string("Settings.Audio", "MUSIC_TRACK", "default:6"));
        return default_track(id) ? id : -1;
    } catch (const std::runtime_error& e) {
        TraceLog(LOG_WARNING, "Ignoring music setting: %s", e.what());
        return -1;
    }
}

const audio::Track* LevelSet::default_track(int id) {
    const auto& bank = default_tracks();
    auto it = bank.find(id);
    return it == bank.end() ? nullptr : &it->second;
}

const audio::Track* LevelSet::track(int id) const {
    if (id >= defaultBase)
        return default_track(id);
    auto it = tracks.find(id);
    return it == tracks.end() ? nullptr : &it->second;
}

const audio::Track* LevelSet::music_for(const LevelInfo& level, int global) const {
    if (auto* selected = track(level.track))
        return selected;
    if (auto* selected = track(music))
        return selected;
    return default_track(global);
}

std::string LevelSet::display_name() const {
#ifdef __EMSCRIPTEN__
    // Distinguish an imported copy from the bundled set without renaming it on disk.
    if (!levels.empty()) {
        const std::string folder = GetDirectoryPath(levels.front().path.c_str());
        if (folder.find(LevelLibrary::root()) == 0)
            return name + "  [" + GetFileName(folder.c_str()) + "]";
    }
#endif
    return name;
}

LevelSet LevelSet::read(const std::string& directory) {
    std::ifstream file(directory + "/levelset.ini");
    if (!file)
        throw std::runtime_error("Cannot open levelset.ini");
    inipp::Ini<char> ini;
    ini.parse(file);
    if (!ini.errors.empty())
        throw std::runtime_error("Bad INI entry: " + ini.errors.front());
    auto& header = ini.sections["Set.Overview"];
    if (number(header, "LEVELSET_FORMAT") || number(header, "LEVELSET_FORMAT_REV") ||
        required(header, "LEVELSET_RULESET") != "sokoban")
        throw std::runtime_error("Expected Sokoban format 0.0");
    LevelSet set;
    set.name = required(header, "LEVELSET_NAME");
    set.author = header["LEVELSET_AUTHOR"];
    set.description = header["LEVELSET_DESCRIPTION"];
    set.tracks = read_tracks(ini, 0);
    if (header.count("LEVELSET_TRACK"))
        set.music = track_id(header.at("LEVELSET_TRACK"));
    const usize count = number(header, "LEVELSET_COUNT");
    if (!count || count + 1 > ini.sections.size())
        throw std::runtime_error("Missing level sections");
    for (usize i = 0; i < count; ++i) {
        auto& section = ini.sections["Set.Levels." + std::to_string(i)];
        LevelInfo level;
        level.id = number(section, "LEVEL_ID");
        if (section.count("LEVEL_TRACK"))
            level.track = track_id(section.at("LEVEL_TRACK"));
        level.name = required(section, "LEVEL_NAME");
        level.description = section["LEVEL_DESCRIPTION"];
        level.hint = section["LEVEL_HINT"];
        level.type = required(section, "LEVEL_COMPLETE_TYPE");
        level.timeout = number(section, "LEVEL_COMPLETE_TIMEOUT_S");
        level.width = number(section, "LEVEL_WIDTH");
        level.height = number(section, "LEVEL_HEIGHT");
        level.x = number(section, "LEVEL_PLAYER_X");
        level.y = number(section, "LEVEL_PLAYER_Y");
        auto valid = required(section, "LEVEL_VALID");
        level.valid = valid == "true" || valid == "1";
        auto data = required(section, "LEVEL_DATA");
        if ((!level.valid && valid != "false" && valid != "0") || level.id != i || level.x >= level.width ||
            level.y >= level.height || level.width > 1048576 / level.height || data.front() == '/' ||
            data.find("..") != std::string::npos)
            throw std::runtime_error("Invalid settings for " + level.name);
        level.path = directory + "/" + data;
        set.levels.push_back(level);
    }
    return set;
}

void LevelLibrary::scan(const std::string& root) {
    sets.clear();
    errors.clear();
    std::vector<std::string> dirs;
    auto collect = [&](const char* path) {
        auto files = LoadDirectoryFiles(path);
        for (unsigned i = 0; i < files.count; ++i) {
            std::string dir = files.paths[i];
            if (FileExists((dir + "/levelset.ini").c_str()))
                dirs.push_back(dir);
        }
        UnloadDirectoryFiles(files);
    };
#ifdef __EMSCRIPTEN__
    // Bundled sets are refreshed with the site. Only user sets live in IDBFS.
    collect("/levels");
#endif
    collect(root.c_str());
    std::sort(dirs.begin(), dirs.end());
    for (const auto& dir : dirs) {
        try {
            sets.push_back(LevelSet::read(dir));
        } catch (const std::exception& e) {
            errors.push_back(dir + " - " + e.what());
        }
    }
    if (dirs.empty())
        errors.push_back("No levelsets found in " + root);
}
