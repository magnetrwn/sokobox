#include "replay.hpp"
#include "browser.hpp"
#include "world.hpp"
#include <cereal/archives/binary.hpp>
#include <zstd.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <ctime>
#include <cctype>

namespace fs = std::filesystem;
namespace {
// Fixed-width fields on all supported targets. Keep the small header readable
// without inflating the action stream when browsing a large replay library.
constexpr u32 magic = 0x31524253; // SBR1
constexpr u16 format = 1, simulation = 1;
constexpr u32 maxEvents = 250000, eventSize = 11;
constexpr usize maxFile = 4 * 1024 * 1024;
constexpr u64 second = 1000000;

void require(bool valid, const char* message = "Invalid replay file") {
    if (!valid)
        throw std::runtime_error(message);
}

template<class Archive>
void header(Archive& ar, ReplayInfo& info, u32& count) {
    u32 tag = magic;
    u16 version = format, rules = simulation;
    ReplayMode mode = ReplayMode::Actions;
    ar(tag, version, rules, mode);
    require(tag == magic && version == format, "Unsupported replay format");
    require(rules == simulation, "Incompatible replay rules");
    require(mode == ReplayMode::Actions, "Unsupported replay mode");
    ar(info.fingerprint, info.id, info.duration, info.moves, info.seed, info.tickUs, info.steps, count);
    require(count && count <= maxEvents && info.moves < count && info.steps && info.tickUs &&
            info.duration <= 365ULL * 86400 * second);
    for (auto* name : {&info.set, &info.level}) {
        u32 length = name->size();
        ar(length);
        require(length && length <= 1024, "Invalid replay name length");
        name->resize(length);
        ar(cereal::binary_data(name->data(), length));
        require(name->find_first_of("\r\n\0", 0, 3) == std::string::npos);
    }
}

u64 hash_bytes(u64 hash, const std::string& bytes) {
    for (unsigned char c : bytes)
        hash = (hash ^ c) * 1099511628211ULL;
    return hash;
}
constexpr u64 basis = 14695981039346656037ULL;
}

const char* Replay::root() {
#ifdef __EMSCRIPTEN__
    return "/sokobox/replays";
#else
    return "replays";
#endif
}

u64 Replay::fingerprint(const LevelInfo& level, const World& board) {
    // Ignore filenames, editor save slots, descriptions and cosmetic animation phases.
    u64 hash = basis;
    for (u64 n : {u64(level.width), u64(level.height), u64(level.x), u64(level.y),
                  u64(level.timeout), u64(level.gem_goal())})
        for (int i = 0; i < 8; ++i)
            hash = (hash ^ u8(n >> (8 * i))) * 1099511628211ULL;
    for (usize i = 0; i < board.size(); ++i) {
        const auto& cell = board.data()[i];
        for (usize j = 0; j < cell.stacked_tiles.size(); ++j) {
            hash = (hash ^ cell.stacked_tiles[j]) * 1099511628211ULL;
            if (cell.stacked_tiles[j] == WorldElement::END)
                break;
            hash = (hash ^ cell.tileset[j]) * 1099511628211ULL;
            hash = (hash ^ cell.animation_steps[j]) * 1099511628211ULL;
        }
    }
    return hash;
}

Replay Replay::read(const std::string& path, bool headerOnly) {
    std::ifstream file(path, std::ios::binary);
    require(bool(file), "Cannot open replay");
    cereal::BinaryInputArchive ar(file);
    Replay result;
    u32 count = 0;
    header(ar, result.info, count);
    if (headerOnly)
        return result;
    const auto offset = file.tellg();
    file.seekg(0, std::ios::end);
    auto size = file.tellg();
    require(size > offset && size <= std::streamoff(maxFile));
    file.seekg(0);
    require(size - offset > std::streamoff(sizeof(u64)));
    std::string bytes(usize(size) - sizeof(u64), '\0');
    require(bool(file.read(bytes.data(), bytes.size())));
    u64 checksum;
    ar(checksum);
    require(hash_bytes(basis, bytes) == checksum, "Damaged replay");
    std::string raw(count * eventSize, '\0');
    require(ZSTD_decompress(raw.data(), raw.size(), bytes.data() + offset, bytes.size() - offset) == raw.size(),
            "Invalid replay actions");
    std::istringstream input(raw, std::ios::binary);
    cereal::BinaryInputArchive actions(input);
    u64 previous = 0;
    result.events.resize(count);
    for (usize i = 0; i < count; ++i) {
        auto& event = result.events[i];
        actions(event.us, event.ticks, event.action);
        require(event.us >= previous && event.us <= result.info.duration && event.ticks <= 512 &&
                event.action <= Action::Finish && (event.action == Action::Finish) == (i + 1 == count));
        previous = event.us;
    }
    require(previous == result.info.duration);
    return result;
}

std::string Replay::save(const std::string& directory) const {
    require(!events.empty() && events.size() <= maxEvents, "Replay exceeds the event limit");
    std::ostringstream stream(std::ios::binary), raw(std::ios::binary);
    cereal::BinaryOutputArchive ar(stream), actions(raw);
    auto metadata = info;
    u32 count = events.size();
    header(ar, metadata, count);
    for (const auto& event : events)
        actions(event.us, event.ticks, event.action);
    const auto data = raw.str();
    std::string packed(ZSTD_compressBound(data.size()), '\0');
    const auto length = ZSTD_compress(packed.data(), packed.size(), data.data(), data.size(), 5);
    require(!ZSTD_isError(length), "Cannot compress replay");
    stream.write(packed.data(), length);
    ar(hash_bytes(basis, stream.str()));

    fs::create_directories(directory);
    std::string slug;
    for (unsigned char c : info.level) {
        if (slug.size() >= 48) break;
        slug += std::isalnum(c) ? char(c) : '-';
    }
    const auto base = directory + "/" + std::to_string(std::time(nullptr)) + "-" + slug;
    auto path = base + ".sbr";
    for (int n = 2; fs::exists(path); ++n)
        path = base + "-" + std::to_string(n) + ".sbr";
    const auto temp = path + ".tmp";
    std::ofstream out(temp, std::ios::binary);
    out << stream.str();
    out.close();
    if (!out || std::rename(temp.c_str(), path.c_str())) {
        std::remove(temp.c_str());
        throw std::runtime_error("Cannot save replay");
    }
    persist_browser_files();
    return path;
}

void ReplayLibrary::scan(const std::string& directory) {
    entries.clear();
    errors.clear();
    try {
        if (!fs::exists(directory)) return;
        for (const auto& file : fs::directory_iterator(directory)) {
            if (file.path().extension() != ".sbr" || !file.is_regular_file()) continue;
            const auto path = file.path().string();
            try {
                entries.push_back({path, Replay::read(path, true).info});
            } catch (const std::exception& e) {
                errors.push_back(file.path().filename().string() + " - " + e.what());
            }
        }
        std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.path > b.path; });
    } catch (const std::exception& e) {
        errors.push_back(e.what());
    }
}
